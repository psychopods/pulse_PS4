#include "audio/MusicPlayer.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <new>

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

        SDL_AudioSpec desiredSpec = sourceSpec;
        desiredSpec.callback = AudioCallback;
        desiredSpec.userdata = this;

        SDL_AudioDeviceID newDevice = SDL_OpenAudioDevice(
            nullptr,
            0,
            &desiredSpec,
            &obtainedSpec_,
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

            SDL_FreeWAV(sourceBuffer);
            return false;
        }

        SDL_AudioCVT converter{};

        const int conversionNeeded = SDL_BuildAudioCVT(
            &converter,
            sourceSpec.format,
            sourceSpec.channels,
            sourceSpec.freq,
            obtainedSpec_.format,
            obtainedSpec_.channels,
            obtainedSpec_.freq
        );

        if (conversionNeeded < 0)
        {
            std::printf(
                "Pulse Audio: Audio conversion setup failed: %s\n",
                SDL_GetError()
            );

            SDL_CloseAudioDevice(newDevice);
            SDL_FreeWAV(sourceBuffer);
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
                SDL_FreeWAV(sourceBuffer);
                return false;
            }
            std::memcpy(finalBuffer, sourceBuffer, sourceLength);
        }
        else
        {
            if (sourceLength > static_cast<Uint32>(std::numeric_limits<int>::max()))
            {
                std::printf("Pulse Audio: WAV is too large to convert.\n");
                SDL_CloseAudioDevice(newDevice);
                SDL_FreeWAV(sourceBuffer);
                return false;
            }

            converter.len = static_cast<int>(sourceLength);

            if (converter.len_mult <= 0 ||
                converter.len > std::numeric_limits<int>::max() / converter.len_mult)
            {
                std::printf("Pulse Audio: Invalid audio conversion size.\n");
                SDL_CloseAudioDevice(newDevice);
                SDL_FreeWAV(sourceBuffer);
                return false;
            }

            const int capacity =
                converter.len * converter.len_mult;

            Uint8* conversionBuffer =
                static_cast<Uint8*>(SDL_malloc(capacity));

            if (!conversionBuffer)
            {
                std::printf("Pulse Audio: Could not allocate conversion buffer.\n");
                SDL_CloseAudioDevice(newDevice);
                SDL_FreeWAV(sourceBuffer);
                return false;
            }

            std::memcpy(
                conversionBuffer,
                sourceBuffer,
                sourceLength
            );

            converter.buf = conversionBuffer;

            if (SDL_ConvertAudio(&converter) < 0)
            {
                std::printf(
                    "Pulse Audio: Conversion failed: %s\n",
                    SDL_GetError()
                );

                SDL_free(conversionBuffer);
                SDL_CloseAudioDevice(newDevice);
                SDL_FreeWAV(sourceBuffer);

                return false;
            }

            finalBuffer = conversionBuffer;
            finalLength = static_cast<Uint32>(converter.len_cvt);
        }

        SDL_FreeWAV(sourceBuffer);

        ClearTrack();

        device_ = newDevice;
        audioBuffer_ = finalBuffer;
        audioLength_ = finalLength;
        audioPosition_.store(0);
        playing_.store(false);

        SDL_PauseAudioDevice(device_, 1);

        std::printf(
            "Pulse Audio: Loaded %s (%.2f seconds)\n",
            path,
            GetDurationSeconds()
        );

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
