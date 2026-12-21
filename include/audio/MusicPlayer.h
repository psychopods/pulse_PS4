#pragma once

#include <SDL2/SDL.h>
#include <cstdint>
#include <atomic>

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

        SDL_AudioDeviceID device_;

        Uint8* audioBuffer_;
        Uint32 audioLength_;
        std::atomic<Uint32> audioPosition_;

        SDL_AudioSpec obtainedSpec_;

        bool initialized_;
        std::atomic<bool> playing_;
    };
}
