#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#ifdef PULSE_DESKTOP
#include <thread>
#endif

namespace Pulse
{
    struct Track
    {
        std::string path;
        std::string title;
        std::string artworkPath;
    };

    class MusicLibrary
    {
    public:
        MusicLibrary() = default;
        ~MusicLibrary();

        MusicLibrary(const MusicLibrary&) = delete;
        MusicLibrary& operator=(const MusicLibrary&) = delete;

        bool Scan(const std::vector<std::string>& roots);
        void Shutdown();

        bool IsScanning() const;
        std::shared_ptr<const std::vector<Track>> GetTracks() const;

    private:
#ifdef PULSE_DESKTOP
        void ScanWorker(std::vector<std::string> roots);

        std::thread worker_;
#endif
        std::atomic<bool> scanning_{false};
        std::shared_ptr<const std::vector<Track>> tracks_ =
            std::make_shared<const std::vector<Track>>();
    };
}
