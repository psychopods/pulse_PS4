#include "audio/MusicPlayer.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <limits>
#include <new>
#include <string>
#include <vector>

#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"

namespace Pulse
{
    MusicPlayer::MusicPlayer()
        : device_(0),
          audioBuffer_(nullptr),
          audioLength_(0),
          audioPosition_(0),
          obtainedSpec_{},
          initialized_(false),
          playing_(false)
    {
    }

    MusicPlayer::~MusicPlayer()
    {
        Shutdown();
    }

    bool MusicPlayer::Initialize()
    {
        if (initialized_)
            return true;

        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
        {
            std::printf(
                "Pulse Audio: SDL initialization failed: %s\n",
                SDL_GetError()
            );

            return false;
        }

        initialized_ = true;

        std::printf("Pulse Audio: Music engine initialized.\n");

        return true;
    }

    bool MusicPlayer::LoadWav(const char* path)
    {
        if (!initialized_ || !path)
            return false;

        Stop();

        SDL_AudioSpec sourceSpec{};
        Uint8* sourceBuffer = nullptr;
        Uint32 sourceLength = 0;

        if (!SDL_LoadWAV(
                path,
                &sourceSpec,
                &sourceBuffer,
                &sourceLength))
        {
            std::printf(
                "Pulse Audio: Could not load WAV: %s\n",
                SDL_GetError()
            );

            return false;
        }

        const bool loaded = LoadPcm(sourceSpec, sourceBuffer, sourceLength);
        SDL_FreeWAV(sourceBuffer);
        if (loaded)
        {
            std::printf(
                "Pulse Audio: Loaded %s (%.2f seconds)\n",
                path,
                GetDurationSeconds()
            );
        }
        return loaded;
    }

    bool MusicPlayer::LoadMp3(const char* path)
    {
        if (!initialized_ || !path)
            return false;

        Stop();

        SDL_RWops* source = SDL_RWFromFile(path, "rb");
        if (!source)
        {
            std::printf(
                "Pulse Audio: Could not open MP3: %s\n",
                SDL_GetError()
            );
            return false;
        }

        constexpr Sint64 MAX_MP3_FILE_BYTES = 64 * 1024 * 1024;
        const Sint64 encodedLength = SDL_RWsize(source);
        if (encodedLength <= 0 || encodedLength > MAX_MP3_FILE_BYTES ||
            encodedLength > std::numeric_limits<int>::max())
        {
            std::printf("Pulse Audio: MP3 size is unsupported.\n");
            SDL_RWclose(source);
            return false;
        }

        size_t encodedSize = 0;
        Uint8* encoded = static_cast<Uint8*>(
            SDL_LoadFile_RW(source, &encodedSize, 1)
        );
        if (!encoded)
        {
            std::printf(
                "Pulse Audio: Could not read MP3: %s\n",
                SDL_GetError()
            );
            return false;
        }

        if (encodedSize != static_cast<size_t>(encodedLength))
        {
            std::printf("Pulse Audio: MP3 file changed while being read.\n");
            SDL_free(encoded);
            return false;
        }

        constexpr size_t MAX_DECODED_BYTES = 256 * 1024 * 1024;
        mp3dec_t decoder{};
        mp3dec_init(&decoder);

        std::vector<mp3d_sample_t> decodedSamples;
        mp3d_sample_t frameSamples[MINIMP3_MAX_SAMPLES_PER_FRAME];
        int outputChannels = 0;
        int outputFrequency = 0;
        size_t offset = 0;
        bool decodeFailed = false;

        while (offset < encodedSize)
        {
            mp3dec_frame_info_t frameInfo{};
            const int available = static_cast<int>(encodedSize - offset);
            const int samplesPerChannel = mp3dec_decode_frame(
                &decoder,
                encoded + offset,
                available,
                frameSamples,
                &frameInfo
            );

            if (frameInfo.frame_bytes <= 0 ||
                frameInfo.frame_bytes > available)
            {
                break;
            }
            offset += static_cast<size_t>(frameInfo.frame_bytes);

            if (samplesPerChannel <= 0)
                continue;

            if (frameInfo.layer != 3 ||
                (frameInfo.channels != 1 && frameInfo.channels != 2) ||
                frameInfo.hz <= 0)
            {
                std::printf("Pulse Audio: MP3 stream has invalid frame data.\n");
                decodeFailed = true;
                break;
            }

            if (outputChannels == 0)
            {
                outputChannels = frameInfo.channels;
                outputFrequency = frameInfo.hz;
            }
            else if (frameInfo.channels != outputChannels ||
                     frameInfo.hz != outputFrequency)
            {
                std::printf(
                    "Pulse Audio: MP3 changes format mid-track; not supported.\n"
                );
                decodeFailed = true;
                break;
            }

            const size_t sampleCount =
                static_cast<size_t>(samplesPerChannel) * outputChannels;
            const size_t currentBytes =
                decodedSamples.size() * sizeof(mp3d_sample_t);
            const size_t frameBytes = sampleCount * sizeof(mp3d_sample_t);
            if (frameBytes > MAX_DECODED_BYTES - currentBytes)
            {
                std::printf("Pulse Audio: Decoded MP3 exceeds memory limit.\n");
                decodeFailed = true;
                break;
            }

            try
            {
                decodedSamples.insert(
                    decodedSamples.end(),
                    frameSamples,
                    frameSamples + sampleCount
                );
            }
            catch (const std::bad_alloc&)
            {
                std::printf("Pulse Audio: Not enough memory to decode MP3.\n");
                decodeFailed = true;
                break;
            }
        }

        SDL_free(encoded);

        if (decodeFailed || decodedSamples.empty())
        {
            if (decodedSamples.empty() && !decodeFailed)
                std::printf("Pulse Audio: No valid MP3 audio frames found.\n");
            return false;
        }

        SDL_AudioSpec sourceSpec{};
        sourceSpec.freq = outputFrequency;
        sourceSpec.format = AUDIO_S16SYS;
        sourceSpec.channels = static_cast<Uint8>(outputChannels);
        sourceSpec.samples = 4096;

        const size_t decodedBytes =
            decodedSamples.size() * sizeof(mp3d_sample_t);
        if (decodedBytes > std::numeric_limits<Uint32>::max())
        {
            std::printf("Pulse Audio: Decoded MP3 is too large.\n");
            return false;
        }

        const bool loaded = LoadPcm(
            sourceSpec,
            reinterpret_cast<const Uint8*>(decodedSamples.data()),
            static_cast<Uint32>(decodedBytes)
        );
        if (loaded)
        {
            std::printf(
                "Pulse Audio: Loaded %s (%.2f seconds)\n",
                path,
                GetDurationSeconds()
            );
        }
        return loaded;
    }

    bool MusicPlayer::LoadAudio(const char* path)
    {
        if (!path)
            return false;

        const char* extension = std::strrchr(path, '.');
        const char* slash = std::strrchr(path, '/');
        const char* backslash = std::strrchr(path, '\\');
        if (backslash && (!slash || backslash > slash))
            slash = backslash;

        if (!extension || (slash && extension < slash))
        {
            std::printf("Pulse Audio: Audio file has no supported extension.\n");
            return false;
        }

        std::string suffix(extension);
        std::transform(
            suffix.begin(),
            suffix.end(),
            suffix.begin(),
            [](unsigned char character)
            {
                return static_cast<char>(std::tolower(character));
            }
        );

        if (suffix == ".wav")
            return LoadWav(path);
        if (suffix == ".mp3")
            return LoadMp3(path);

        std::printf(
            "Pulse Audio: Unsupported audio format: %s\n",
            suffix.c_str()
        );
        return false;
    }

    bool MusicPlayer::LoadPcm(
        const SDL_AudioSpec& sourceSpec,
        const Uint8* sourceBuffer,
        Uint32 sourceLength
    )
    {
        if (!sourceBuffer || sourceLength == 0 ||
            sourceSpec.freq <= 0 || sourceSpec.channels == 0)
        {
            std::printf("Pulse Audio: Decoded audio data is invalid.\n");
            return false;
        }

        SDL_AudioSpec desiredSpec = sourceSpec;
        desiredSpec.callback = AudioCallback;
        desiredSpec.userdata = this;
        SDL_AudioSpec newObtainedSpec{};

        SDL_AudioDeviceID newDevice = SDL_OpenAudioDevice(
            nullptr,
            0,
            &desiredSpec,
            &newObtainedSpec,
            SDL_AUDIO_ALLOW_FREQUENCY_CHANGE |
            SDL_AUDIO_ALLOW_FORMAT_CHANGE |
            SDL_AUDIO_ALLOW_CHANNELS_CHANGE
        );

        if (newDevice == 0)
        {
            std::printf(
                "Pulse Audio: Could not open audio device: %s\n",
                SDL_GetError()
            );

            return false;
        }

        SDL_AudioCVT converter{};
        const int conversionNeeded = SDL_BuildAudioCVT(
            &converter,
            sourceSpec.format,
            sourceSpec.channels,
            sourceSpec.freq,
            newObtainedSpec.format,
            newObtainedSpec.channels,
            newObtainedSpec.freq
        );

        if (conversionNeeded < 0)
        {
            std::printf(
                "Pulse Audio: Audio conversion setup failed: %s\n",
                SDL_GetError()
            );
            SDL_CloseAudioDevice(newDevice);
            return false;
        }

        Uint8* finalBuffer = nullptr;
        Uint32 finalLength = sourceLength;

        if (conversionNeeded == 0)
        {
            finalBuffer = static_cast<Uint8*>(SDL_malloc(sourceLength));
            if (!finalBuffer)
            {
                std::printf("Pulse Audio: Could not allocate PCM buffer.\n");
                SDL_CloseAudioDevice(newDevice);
                return false;
            }
            std::memcpy(finalBuffer, sourceBuffer, sourceLength);
        }
        else
        {
            if (sourceLength >
                static_cast<Uint32>(std::numeric_limits<int>::max()))
            {
                std::printf("Pulse Audio: Audio is too large to convert.\n");
                SDL_CloseAudioDevice(newDevice);
                return false;
            }

            converter.len = static_cast<int>(sourceLength);
            if (converter.len_mult <= 0 ||
                converter.len >
                    std::numeric_limits<int>::max() / converter.len_mult)
            {
                std::printf("Pulse Audio: Invalid audio conversion size.\n");
                SDL_CloseAudioDevice(newDevice);
                return false;
            }

            const int capacity = converter.len * converter.len_mult;
            Uint8* conversionBuffer =
                static_cast<Uint8*>(SDL_malloc(capacity));
            if (!conversionBuffer)
            {
                std::printf(
                    "Pulse Audio: Could not allocate conversion buffer.\n"
                );
                SDL_CloseAudioDevice(newDevice);
                return false;
            }

            std::memcpy(conversionBuffer, sourceBuffer, sourceLength);
            converter.buf = conversionBuffer;

            if (SDL_ConvertAudio(&converter) < 0 ||
                converter.len_cvt <= 0 ||
                converter.len_cvt > capacity)
            {
                std::printf(
                    "Pulse Audio: Conversion failed: %s\n",
                    SDL_GetError()
                );
                SDL_free(conversionBuffer);
                SDL_CloseAudioDevice(newDevice);
                return false;
            }

            finalBuffer = conversionBuffer;
            finalLength = static_cast<Uint32>(converter.len_cvt);
        }

        const Uint32 frameSize =
            SDL_AUDIO_BITSIZE(newObtainedSpec.format) / 8 *
            newObtainedSpec.channels;
        if (frameSize == 0 || finalLength % frameSize != 0)
        {
            std::printf("Pulse Audio: Converted PCM is not frame-aligned.\n");
            SDL_free(finalBuffer);
            SDL_CloseAudioDevice(newDevice);
            return false;
        }

        ClearTrack();

        device_ = newDevice;
        audioBuffer_ = finalBuffer;
        audioLength_ = finalLength;
        obtainedSpec_ = newObtainedSpec;
        audioPosition_.store(0);
        playing_.store(false);

        SDL_PauseAudioDevice(device_, 1);

        return true;
    }

    void MusicPlayer::AudioCallback(
        void* userdata,
        Uint8* stream,
        int length
    )
    {
        MusicPlayer* player =
            static_cast<MusicPlayer*>(userdata);

        if (!player || !stream || length <= 0)
            return;

        SDL_memset(stream, 0, length);

        if (!player->playing_.load() || !player->audioBuffer_)
            return;

        const Uint32 position = player->audioPosition_.load();
        const Uint32 remaining =
            position >= player->audioLength_
                ? 0
                : player->audioLength_ - position;

        const Uint32 frameSize =
            SDL_AUDIO_BITSIZE(player->obtainedSpec_.format) / 8 *
            player->obtainedSpec_.channels;

        Uint32 amount = std::min(
            remaining,
            static_cast<Uint32>(length)
        );

        if (frameSize > 0)
            amount -= amount % frameSize;

        if (amount > 0)
        {
            SDL_memcpy(
                stream,
                player->audioBuffer_ + position,
                amount
            );

            player->audioPosition_.fetch_add(amount);
        }

        if (player->audioPosition_.load() >= player->audioLength_)
            player->playing_.store(false);
    }

    void MusicPlayer::Play()
    {
        if (!device_ || !audioBuffer_)
            return;

        SDL_LockAudioDevice(device_);

        if (audioPosition_.load() >= audioLength_)
            audioPosition_.store(0);

        playing_.store(true);

        SDL_UnlockAudioDevice(device_);

        SDL_PauseAudioDevice(device_, 0);
    }

    void MusicPlayer::Pause()
    {
        if (!device_)
            return;

        SDL_PauseAudioDevice(device_, 1);

        SDL_LockAudioDevice(device_);
        playing_.store(false);
        SDL_UnlockAudioDevice(device_);
    }

    void MusicPlayer::Stop()
    {
        if (!device_)
        {
            playing_.store(false);
            audioPosition_.store(0);
            return;
        }

        SDL_PauseAudioDevice(device_, 1);

        SDL_LockAudioDevice(device_);

        playing_.store(false);
        audioPosition_.store(0);

        SDL_UnlockAudioDevice(device_);
    }

    bool MusicPlayer::IsPlaying() const
    {
        if (!device_)
            return false;

        SDL_LockAudioDevice(device_);
        const bool result = playing_.load();
        SDL_UnlockAudioDevice(device_);

        return result;
    }

    double MusicPlayer::GetPositionSeconds() const
    {
        if (!device_ || obtainedSpec_.freq <= 0 ||
            obtainedSpec_.channels == 0)
            return 0.0;

        SDL_LockAudioDevice(device_);

        const Uint32 position = audioPosition_.load();
        const Uint32 bytesPerSecond =
            obtainedSpec_.freq *
            obtainedSpec_.channels *
            SDL_AUDIO_BITSIZE(obtainedSpec_.format) / 8;

        SDL_UnlockAudioDevice(device_);

        if (bytesPerSecond == 0)
            return 0.0;

        return static_cast<double>(position) / bytesPerSecond;
    }

    double MusicPlayer::GetDurationSeconds() const
    {
        if (!device_ || obtainedSpec_.freq <= 0 ||
            obtainedSpec_.channels == 0)
            return 0.0;

        const Uint32 bytesPerSecond =
            obtainedSpec_.freq *
            obtainedSpec_.channels *
            SDL_AUDIO_BITSIZE(obtainedSpec_.format) / 8;

        if (bytesPerSecond == 0)
            return 0.0;

        return static_cast<double>(audioLength_) / bytesPerSecond;
    }

    void MusicPlayer::ClearTrack()
    {
        if (device_)
        {
            SDL_PauseAudioDevice(device_, 1);
            SDL_CloseAudioDevice(device_);
            device_ = 0;
        }

        SDL_free(audioBuffer_);

        audioBuffer_ = nullptr;
        audioLength_ = 0;
        audioPosition_.store(0);
        playing_.store(false);
    }

    void MusicPlayer::Shutdown()
    {
        if (!initialized_)
            return;

        ClearTrack();

        SDL_QuitSubSystem(SDL_INIT_AUDIO);

        initialized_ = false;
    }
}
