#pragma once

#include <SDL2/SDL.h>
#include <cstdint>
#include <atomic>

#ifndef PULSE_DESKTOP
#include "audio/AvPlayerCompatibility.h"
#include <mutex>
#include <thread>
#endif

namespace Pulse
{
    class MusicPlayer
    {
    public:
        MusicPlayer();
        ~MusicPlayer();

        MusicPlayer(const MusicPlayer&) = delete;
        MusicPlayer& operator=(const MusicPlayer&) = delete;

        bool Initialize();
        bool LoadWav(const char* path);
        bool LoadMp3(const char* path);
        bool LoadM4a(const char* path);
        bool LoadAudio(const char* path);

        void Play();
        void Pause();
        void Stop();
        void Shutdown();

        bool IsPlaying() const;

        double GetPositionSeconds() const;
        double GetDurationSeconds() const;

    private:
        static void AudioCallback(
            void* userdata,
            Uint8* stream,
            int length
        );

        void ClearTrack();
        bool LoadPcm(
            const SDL_AudioSpec& sourceSpec,
            const Uint8* sourceBuffer,
            Uint32 sourceLength
        );

#ifndef PULSE_DESKTOP
        void M4aDecodeWorker();

        PulseAvPlayerHandle m4aPlayer_;
        std::thread m4aDecoderThread_;
        std::mutex m4aApiMutex_;
        std::atomic<bool> m4aWorkerRunning_;
        std::atomic<bool> m4aDecodeFinished_;
        std::atomic<bool> m4aStarted_;
        std::atomic<uint64_t> m4aTotalQueuedBytes_;
        double m4aDurationSeconds_;
        SDL_AudioSpec m4aSourceSpec_;
#endif

        SDL_AudioDeviceID device_;

        Uint8* audioBuffer_;
        Uint32 audioLength_;
        std::atomic<Uint32> audioPosition_;

        SDL_AudioSpec obtainedSpec_;

        bool initialized_;
        std::atomic<bool> playing_;
    };
}
