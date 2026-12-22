#include "audio/MusicPlayer.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <string>
#include <system_error>
#include <vector>

#ifdef PULSE_DESKTOP
#include <csignal>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#else
#include "audio/AvPlayerCompatibility.h"
#include <orbis/Sysmodule.h>
#endif

#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"

#ifdef PULSE_DESKTOP
extern char** environ;
#endif

namespace Pulse
{
#ifndef PULSE_DESKTOP
    namespace
    {
        void* AvPlayerAllocate(void*, uint32_t alignment, uint32_t size)
        {
            alignment = std::max<uint32_t>(
                alignment,
                static_cast<uint32_t>(sizeof(void*))
            );
            void* allocation = nullptr;
            if (posix_memalign(&allocation, alignment, size) != 0)
                return nullptr;
            return allocation;
        }

        void AvPlayerDeallocate(void*, void* allocation)
        {
            std::free(allocation);
        }

        bool EnsureAvPlayerModule()
        {
            static bool loaded = false;
            if (loaded)
                return true;

            if (sceSysmoduleLoadModule(ORBIS_SYSMODULE_AV_PLAYER) < 0)
                return false;

            loaded = true;
            return true;
        }
    }
#endif

    MusicPlayer::MusicPlayer()
#ifndef PULSE_DESKTOP
        : m4aPlayer_(nullptr),
          m4aWorkerRunning_(false),
          m4aDecodeFinished_(false),
          m4aStarted_(false),
          m4aTotalQueuedBytes_(0),
          m4aDurationSeconds_(0.0),
          m4aSourceSpec_{},
          device_(0),
#else
        : device_(0),
#endif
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

    bool MusicPlayer::LoadM4a(const char* path)
    {
        if (!initialized_ || !path)
            return false;

        Stop();
        bool loaded = false;

#ifdef PULSE_DESKTOP
        constexpr Sint64 MAX_M4A_FILE_BYTES = 64 * 1024 * 1024;
        SDL_RWops* source = SDL_RWFromFile(path, "rb");
        if (!source)
        {
            std::printf(
                "Pulse Audio: Could not open M4A: %s\n",
                SDL_GetError()
            );
            return false;
        }

        const Sint64 encodedLength = SDL_RWsize(source);
        SDL_RWclose(source);
        if (encodedLength <= 0 || encodedLength > MAX_M4A_FILE_BYTES)
        {
            std::printf("Pulse Audio: M4A size is unsupported.\n");
            return false;
        }

        int outputPipe[2];
        if (pipe(outputPipe) != 0)
        {
            std::printf(
                "Pulse Audio: Could not create FFmpeg pipe: %s\n",
                std::strerror(errno)
            );
            return false;
        }

        posix_spawn_file_actions_t actions;
        int spawnResult = posix_spawn_file_actions_init(&actions);
        if (spawnResult != 0)
        {
            std::printf(
                "Pulse Audio: Could not configure FFmpeg process: %s\n",
                std::strerror(spawnResult)
            );
            close(outputPipe[0]);
            close(outputPipe[1]);
            return false;
        }

        spawnResult = posix_spawn_file_actions_adddup2(
            &actions,
            outputPipe[1],
            STDOUT_FILENO
        );
        if (spawnResult == 0)
            spawnResult = posix_spawn_file_actions_addclose(
                &actions,
                outputPipe[0]
            );
        if (spawnResult == 0)
            spawnResult = posix_spawn_file_actions_addclose(
                &actions,
                outputPipe[1]
            );
        if (spawnResult != 0)
        {
            std::printf(
                "Pulse Audio: Could not configure FFmpeg process: %s\n",
                std::strerror(spawnResult)
            );
            posix_spawn_file_actions_destroy(&actions);
            close(outputPipe[0]);
            close(outputPipe[1]);
            return false;
        }

        char* decoderArguments[] = {
            const_cast<char*>("ffmpeg"),
            const_cast<char*>("-v"),
            const_cast<char*>("error"),
            const_cast<char*>("-nostdin"),
            const_cast<char*>("-i"),
            const_cast<char*>(path),
            const_cast<char*>("-map"),
            const_cast<char*>("0:a:0"),
            const_cast<char*>("-f"),
            const_cast<char*>("s16le"),
            const_cast<char*>("-acodec"),
            const_cast<char*>("pcm_s16le"),
            const_cast<char*>("-ar"),
            const_cast<char*>("44100"),
            const_cast<char*>("-ac"),
            const_cast<char*>("2"),
            const_cast<char*>("pipe:1"),
            nullptr
        };
        pid_t decoder = 0;
        spawnResult = posix_spawnp(
            &decoder,
            "ffmpeg",
            &actions,
            nullptr,
            decoderArguments,
            environ
        );
        posix_spawn_file_actions_destroy(&actions);

        close(outputPipe[1]);
        if (spawnResult != 0)
        {
            std::printf(
                "Pulse Audio: Could not start FFmpeg: %s\n",
                std::strerror(spawnResult)
            );
            close(outputPipe[0]);
            return false;
        }

        constexpr size_t MAX_DECODED_BYTES = 256 * 1024 * 1024;
        std::vector<Uint8> decodedAudio;
        Uint8 readBuffer[16384];
        bool readFailed = false;
        bool exceededLimit = false;

        while (true)
        {
            const ssize_t bytesRead = read(
                outputPipe[0],
                readBuffer,
                sizeof(readBuffer)
            );
            if (bytesRead < 0)
            {
                if (errno == EINTR)
                    continue;

                std::printf(
                    "Pulse Audio: Could not read FFmpeg output: %s\n",
                    std::strerror(errno)
                );
                readFailed = true;
                break;
            }
            if (bytesRead == 0)
                break;

            const size_t byteCount = static_cast<size_t>(bytesRead);
            if (byteCount > MAX_DECODED_BYTES - decodedAudio.size())
            {
                std::printf("Pulse Audio: Decoded M4A exceeds memory limit.\n");
                exceededLimit = true;
                kill(decoder, SIGKILL);
                break;
            }

            try
            {
                decodedAudio.insert(
                    decodedAudio.end(),
                    readBuffer,
                    readBuffer + byteCount
                );
            }
            catch (const std::bad_alloc&)
            {
                std::printf(
                    "Pulse Audio: Not enough memory to decode M4A.\n"
                );
                readFailed = true;
                kill(decoder, SIGKILL);
                break;
            }
        }

        close(outputPipe[0]);

        int decoderStatus = 0;
        while (waitpid(decoder, &decoderStatus, 0) < 0)
        {
            if (errno != EINTR)
            {
                std::printf(
                    "Pulse Audio: Could not wait for FFmpeg: %s\n",
                    std::strerror(errno)
                );
                readFailed = true;
                break;
            }
        }

        if (readFailed || exceededLimit ||
            !WIFEXITED(decoderStatus) || WEXITSTATUS(decoderStatus) != 0)
        {
            if (!readFailed && !exceededLimit)
                std::printf("Pulse Audio: FFmpeg could not decode M4A.\n");
            return false;
        }

        if (decodedAudio.empty() || decodedAudio.size() % 4 != 0)
        {
            std::printf("Pulse Audio: FFmpeg returned invalid M4A audio.\n");
            return false;
        }

        SDL_AudioSpec sourceSpec{};
        sourceSpec.freq = 44100;
        sourceSpec.format = AUDIO_S16LSB;
        sourceSpec.channels = 2;
        sourceSpec.samples = 4096;

        loaded = LoadPcm(
            sourceSpec,
            decodedAudio.data(),
            static_cast<Uint32>(decodedAudio.size())
        );
#else
        ClearTrack();

        if (!EnsureAvPlayerModule())
        {
            std::printf("Pulse Audio: Could not load the PS4 media player.\n");
            return false;
        }

        PulseAvPlayerInitData initData{};
        initData.memory.allocate = AvPlayerAllocate;
        initData.memory.deallocate = AvPlayerDeallocate;
        initData.memory.allocateTexture = AvPlayerAllocate;
        initData.memory.deallocateTexture = AvPlayerDeallocate;
        initData.numOutputVideoFrameBuffers = 0;
        initData.basePriority = 700;
        PulseAvPlayerHandle player = sceAvPlayerInit(&initData);
        if (!player)
        {
            std::printf("Pulse Audio: Could not initialize the PS4 media player.\n");
            return false;
        }

        if (sceAvPlayerAddSource(player, path) < 0)
        {
            std::printf("Pulse Audio: Could not open M4A in the PS4 media player.\n");
            sceAvPlayerClose(player);
            return false;
        }

        int channels = 0;
        int frequency = 0;
        uint64_t durationMilliseconds = 0;
        const int streamCount = sceAvPlayerStreamCount(player);
        for (int streamId = 0; streamId < streamCount; ++streamId)
        {
            PulseAvPlayerStreamInfo streamInfo{};
            if (sceAvPlayerGetStreamInfo(
                    player,
                    static_cast<uint32_t>(streamId),
                    &streamInfo
                ) == 0 &&
                streamInfo.type == 1)
            {
                channels = streamInfo.details.audio.channelCount;
                frequency = static_cast<int>(
                    streamInfo.details.audio.sampleRate
                );
                durationMilliseconds = streamInfo.duration;
                break;
            }
        }

        if ((channels != 1 && channels != 2) || frequency <= 0)
        {
            std::printf(
                "Pulse Audio: M4A has no supported PS4 audio stream.\n"
            );
            sceAvPlayerClose(player);
            return false;
        }

        SDL_AudioSpec desiredSpec{};
        desiredSpec.freq = 48000;
        desiredSpec.format = AUDIO_S16SYS;
        desiredSpec.channels = 2;
        desiredSpec.samples = 1024;

        SDL_AudioSpec newObtainedSpec{};
        SDL_AudioDeviceID newDevice = SDL_OpenAudioDevice(
            nullptr,
            0,
            &desiredSpec,
            &newObtainedSpec,
            SDL_AUDIO_ALLOW_ANY_CHANGE
        );
        if (!newDevice)
        {
            std::printf(
                "Pulse Audio: Could not open audio device for M4A: %s\n",
                SDL_GetError()
            );
            sceAvPlayerClose(player);
            return false;
        }

        m4aPlayer_ = player;
        m4aSourceSpec_ = {};
        m4aSourceSpec_.freq = frequency;
        m4aSourceSpec_.format = AUDIO_S16SYS;
        m4aSourceSpec_.channels = static_cast<Uint8>(channels);
        m4aDurationSeconds_ =
            static_cast<double>(durationMilliseconds) / 1000.0;
        m4aWorkerRunning_.store(false);
        m4aDecodeFinished_.store(false);
        m4aStarted_.store(false);
        m4aTotalQueuedBytes_.store(0);
        device_ = newDevice;
        obtainedSpec_ = newObtainedSpec;
        audioLength_ = 0;
        audioPosition_.store(0);
        playing_.store(false);
        SDL_PauseAudioDevice(device_, 1);
        loaded = true;
#endif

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

#ifndef PULSE_DESKTOP
    void MusicPlayer::M4aDecodeWorker()
    {
        auto lastAudioFrame = std::chrono::steady_clock::now();
        while (m4aWorkerRunning_.load())
        {
            if (!playing_.load())
            {
                SDL_Delay(2);
                continue;
            }

            const Uint32 queuedBytes = SDL_GetQueuedAudioSize(device_);
            const Uint64 bytesPerSecond =
                static_cast<Uint64>(obtainedSpec_.freq) *
                obtainedSpec_.channels *
                SDL_AUDIO_BITSIZE(obtainedSpec_.format) / 8;
            if (bytesPerSecond > 0 && queuedBytes > bytesPerSecond)
            {
                SDL_Delay(2);
                continue;
            }

            PulseAvPlayerFrameInfo frameInfo{};
            bool frameAvailable = false;
            bool playerActive = false;
            {
                std::lock_guard<std::mutex> lock(m4aApiMutex_);
                frameAvailable =
                    sceAvPlayerGetAudioData(m4aPlayer_, &frameInfo) != 0;
                if (!frameAvailable)
                    playerActive = sceAvPlayerIsActive(m4aPlayer_) != 0;
            }

            if (!frameAvailable)
            {
                if (!playerActive)
                {
                    m4aDecodeFinished_.store(true);
                    break;
                }
                if (std::chrono::steady_clock::now() - lastAudioFrame >
                    std::chrono::seconds(10))
                {
                    std::printf(
                        "Pulse Audio: PS4 media player stopped returning audio.\n"
                    );
                    m4aDecodeFinished_.store(true);
                    break;
                }
                SDL_Delay(1);
                continue;
            }

            lastAudioFrame = std::chrono::steady_clock::now();
            const Uint32 frameBytes = frameInfo.details.audio.size;
            const Uint32 frameSize =
                m4aSourceSpec_.channels *
                SDL_AUDIO_BITSIZE(m4aSourceSpec_.format) / 8;
            if (!frameInfo.data || frameSize == 0 || frameBytes == 0 ||
                frameBytes % frameSize != 0 ||
                frameInfo.details.audio.channelCount !=
                    m4aSourceSpec_.channels ||
                frameInfo.details.audio.sampleRate !=
                    static_cast<Uint32>(m4aSourceSpec_.freq))
            {
                std::printf(
                    "Pulse Audio: PS4 media player returned invalid audio.\n"
                );
                m4aDecodeFinished_.store(true);
                break;
            }

            SDL_AudioCVT converter{};
            const int conversionNeeded = SDL_BuildAudioCVT(
                &converter,
                m4aSourceSpec_.format,
                m4aSourceSpec_.channels,
                m4aSourceSpec_.freq,
                obtainedSpec_.format,
                obtainedSpec_.channels,
                obtainedSpec_.freq
            );
            if (conversionNeeded < 0 ||
                frameBytes >
                    static_cast<Uint32>(std::numeric_limits<int>::max()))
            {
                std::printf(
                    "Pulse Audio: Could not configure M4A audio conversion.\n"
                );
                m4aDecodeFinished_.store(true);
                break;
            }

            Uint8* output = frameInfo.data;
            Uint32 outputBytes = frameBytes;
            Uint8* conversionBuffer = nullptr;

            if (conversionNeeded > 0)
            {
                converter.len = static_cast<int>(frameBytes);
                if (converter.len_mult <= 0 ||
                    converter.len >
                        std::numeric_limits<int>::max() /
                            converter.len_mult)
                {
                    std::printf(
                        "Pulse Audio: Invalid M4A conversion buffer size.\n"
                    );
                    m4aDecodeFinished_.store(true);
                    break;
                }

                const int capacity = converter.len * converter.len_mult;
                conversionBuffer =
                    static_cast<Uint8*>(SDL_malloc(capacity));
                if (!conversionBuffer)
                {
                    std::printf(
                        "Pulse Audio: Could not allocate M4A conversion buffer.\n"
                    );
                    m4aDecodeFinished_.store(true);
                    break;
                }

                std::memcpy(conversionBuffer, frameInfo.data, frameBytes);
                converter.buf = conversionBuffer;
                if (SDL_ConvertAudio(&converter) < 0 ||
                    converter.len_cvt <= 0 ||
                    converter.len_cvt > capacity)
                {
                    std::printf(
                        "Pulse Audio: M4A audio conversion failed: %s\n",
                        SDL_GetError()
                    );
                    SDL_free(conversionBuffer);
                    m4aDecodeFinished_.store(true);
                    break;
                }

                output = conversionBuffer;
                outputBytes = static_cast<Uint32>(converter.len_cvt);
            }

            const int queueResult = SDL_QueueAudio(
                device_,
                output,
                outputBytes
            );
            SDL_free(conversionBuffer);
            if (queueResult < 0)
            {
                std::printf(
                    "Pulse Audio: Could not queue M4A audio: %s\n",
                    SDL_GetError()
                );
                m4aDecodeFinished_.store(true);
                break;
            }

            m4aTotalQueuedBytes_.fetch_add(outputBytes);
        }

        m4aWorkerRunning_.store(false);
    }
#endif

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
        if (suffix == ".m4a")
            return LoadM4a(path);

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
#ifndef PULSE_DESKTOP
        if (m4aPlayer_)
        {
            if (!device_)
                return;

            if (m4aDecodeFinished_.load())
            {
                SDL_PauseAudioDevice(device_, 1);
                SDL_ClearQueuedAudio(device_);
                m4aTotalQueuedBytes_.store(0);
                m4aDecodeFinished_.store(false);
                m4aStarted_.store(false);
                int32_t seekResult = 0;
                {
                    std::lock_guard<std::mutex> lock(m4aApiMutex_);
                    seekResult = sceAvPlayerJumpToTime(m4aPlayer_, 0);
                }
                if (seekResult < 0)
                {
                    std::printf(
                        "Pulse Audio: Could not restart PS4 M4A playback.\n"
                    );
                    return;
                }
            }

            if (!m4aStarted_.load())
            {
                int32_t startResult = 0;
                {
                    std::lock_guard<std::mutex> lock(m4aApiMutex_);
                    startResult = sceAvPlayerStart(m4aPlayer_);
                }
                if (startResult < 0)
                {
                    std::printf(
                        "Pulse Audio: Could not start PS4 M4A playback.\n"
                    );
                    return;
                }
                m4aStarted_.store(true);
            }
            else
            {
                int32_t resumeResult = 0;
                {
                    std::lock_guard<std::mutex> lock(m4aApiMutex_);
                    resumeResult = sceAvPlayerResume(m4aPlayer_);
                }
                if (resumeResult < 0)
                {
                    std::printf(
                        "Pulse Audio: Could not resume PS4 M4A playback.\n"
                    );
                    return;
                }
            }

            if (!m4aWorkerRunning_.load())
            {
                if (m4aDecoderThread_.joinable())
                    m4aDecoderThread_.join();

                m4aWorkerRunning_.store(true);
                try
                {
                    m4aDecoderThread_ = std::thread(
                        &MusicPlayer::M4aDecodeWorker,
                        this
                    );
                }
                catch (const std::system_error& error)
                {
                    m4aWorkerRunning_.store(false);
                    playing_.store(false);
                    sceAvPlayerPause(m4aPlayer_);
                    std::printf(
                        "Pulse Audio: Could not start M4A audio thread: %s\n",
                        error.what()
                    );
                    return;
                }
            }

            playing_.store(true);
            SDL_PauseAudioDevice(device_, 0);
            return;
        }
#endif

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

#ifndef PULSE_DESKTOP
        if (m4aPlayer_)
        {
            playing_.store(false);
            if (m4aStarted_.load())
            {
                int32_t pauseResult = 0;
                {
                    std::lock_guard<std::mutex> lock(m4aApiMutex_);
                    pauseResult = sceAvPlayerPause(m4aPlayer_);
                }
                if (pauseResult < 0)
                    std::printf(
                        "Pulse Audio: Could not pause PS4 M4A playback.\n"
                    );
            }
            return;
        }
#endif

        SDL_LockAudioDevice(device_);
        playing_.store(false);
        SDL_UnlockAudioDevice(device_);
    }

    void MusicPlayer::Stop()
    {
#ifndef PULSE_DESKTOP
        if (m4aPlayer_)
        {
            playing_.store(false);
            m4aWorkerRunning_.store(false);
            if (m4aDecoderThread_.joinable())
                m4aDecoderThread_.join();

            if (device_)
            {
                SDL_PauseAudioDevice(device_, 1);
                SDL_ClearQueuedAudio(device_);
            }

            if (m4aStarted_.load())
            {
                sceAvPlayerPause(m4aPlayer_);
                if (sceAvPlayerJumpToTime(m4aPlayer_, 0) < 0)
                    std::printf(
                        "Pulse Audio: Could not reset PS4 M4A playback.\n"
                    );
            }

            m4aStarted_.store(false);
            m4aDecodeFinished_.store(false);
            m4aTotalQueuedBytes_.store(0);
            audioPosition_.store(0);
            return;
        }
#endif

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

#ifndef PULSE_DESKTOP
        if (m4aPlayer_)
        {
            return playing_.load() &&
                !(m4aDecodeFinished_.load() &&
                  SDL_GetQueuedAudioSize(device_) == 0);
        }
#endif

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

#ifndef PULSE_DESKTOP
        if (m4aPlayer_)
        {
            const Uint64 totalBytes = m4aTotalQueuedBytes_.load();
            const Uint64 queuedBytes = SDL_GetQueuedAudioSize(device_);
            const Uint64 playedBytes =
                totalBytes > queuedBytes ? totalBytes - queuedBytes : 0;
            const Uint64 bytesPerSecond =
                static_cast<Uint64>(obtainedSpec_.freq) *
                obtainedSpec_.channels *
                SDL_AUDIO_BITSIZE(obtainedSpec_.format) / 8;
            if (bytesPerSecond == 0)
                return 0.0;

            return std::min(
                static_cast<double>(playedBytes) / bytesPerSecond,
                m4aDurationSeconds_
            );
        }
#endif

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
#ifndef PULSE_DESKTOP
        if (m4aPlayer_)
            return m4aDurationSeconds_;
#endif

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
#ifndef PULSE_DESKTOP
        m4aWorkerRunning_.store(false);
        playing_.store(false);
        if (m4aDecoderThread_.joinable())
            m4aDecoderThread_.join();
#endif

        if (device_)
        {
            SDL_PauseAudioDevice(device_, 1);
#ifndef PULSE_DESKTOP
            if (m4aPlayer_)
                SDL_ClearQueuedAudio(device_);
#endif
            SDL_CloseAudioDevice(device_);
            device_ = 0;
        }

#ifndef PULSE_DESKTOP
        if (m4aPlayer_)
        {
            sceAvPlayerStop(m4aPlayer_);
            sceAvPlayerClose(m4aPlayer_);
            m4aPlayer_ = nullptr;
        }
        m4aDecodeFinished_.store(false);
        m4aStarted_.store(false);
        m4aTotalQueuedBytes_.store(0);
        m4aDurationSeconds_ = 0.0;
        m4aSourceSpec_ = {};
#endif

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
