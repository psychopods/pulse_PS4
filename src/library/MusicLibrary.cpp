#include "library/MusicLibrary.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>
#include <system_error>
#include <utility>

#ifdef PULSE_DESKTOP
#include <filesystem>
#else
#include "audio/MusicPlayer.h"
#endif

namespace Pulse
{
    namespace
    {
        std::string Lowercase(std::string value)
        {
            std::transform(
                value.begin(),
                value.end(),
                value.begin(),
                [](unsigned char character)
                {
                    return static_cast<char>(std::tolower(character));
                }
            );
            return value;
        }
    }

    MusicLibrary::~MusicLibrary()
    {
        Shutdown();
    }

    bool MusicLibrary::Scan(const std::vector<std::string>& roots)
    {
        Shutdown();
        std::atomic_store(
            &tracks_,
            std::make_shared<const std::vector<Track>>()
        );
        scanning_.store(true);

#ifdef PULSE_DESKTOP
        try
        {
            worker_ = std::thread(&MusicLibrary::ScanWorker, this, roots);
        }
        catch (const std::system_error& error)
        {
            std::printf(
                "Pulse Library: Could not start scan: %s\n",
                error.what()
            );
            scanning_.store(false);
            return false;
        }
#else
        (void)roots;
        std::vector<Track> bundledTracks{
            {
            "/app0/assets/audio/test.wav",
            "Test Tone"
            }
        };
        std::atomic_store(
            &tracks_,
            std::make_shared<const std::vector<Track>>(
                std::move(bundledTracks)
            )
        );
        scanning_.store(false);
#endif
        return true;
    }

    void MusicLibrary::Shutdown()
    {
#ifdef PULSE_DESKTOP
        if (worker_.joinable())
            worker_.join();
#endif

        scanning_.store(false);
    }

    bool MusicLibrary::IsScanning() const
    {
        return scanning_.load();
    }

    std::shared_ptr<const std::vector<Track>> MusicLibrary::GetTracks() const
    {
        return std::atomic_load(&tracks_);
    }

#ifdef PULSE_DESKTOP
    void MusicLibrary::ScanWorker(std::vector<std::string> roots)
    {
        namespace fs = std::filesystem;

        constexpr std::size_t MAX_TRACKS = 2000;
        constexpr int MAX_DEPTH = 6;

        std::vector<Track> foundTracks;
        std::set<std::string> seenPaths;

        for (const std::string& root : roots)
        {
            std::error_code error;
            const fs::path rootPath(root);

            if (!fs::is_directory(rootPath, error))
            {
                std::printf(
                    "Pulse Library: Skipping unavailable directory: %s\n",
                    root.c_str()
                );
                continue;
            }

            fs::recursive_directory_iterator iterator(
                rootPath,
                fs::directory_options::skip_permission_denied,
                error
            );
            const fs::recursive_directory_iterator end;

            while (iterator != end && foundTracks.size() < MAX_TRACKS)
            {
                const fs::directory_entry entry = *iterator;
                bool isDirectory = false;
                if (iterator.depth() >= MAX_DEPTH)
                {
                    isDirectory = entry.is_directory(error);
                    if (error)
                    {
                        std::printf(
                            "Pulse Library: Could not inspect entry in %s: %s\n",
                            root.c_str(),
                            error.message().c_str()
                        );
                        error.clear();
                    }
                    else if (isDirectory)
                    {
                        iterator.disable_recursion_pending();
                    }
                }

                error.clear();
                if (entry.is_regular_file(error))
                {
                    const fs::path path = entry.path();

                    if (Lowercase(path.extension().string()) == ".wav")
                    {
                        std::error_code canonicalError;
                        const fs::path canonicalPath =
                            fs::weakly_canonical(path, canonicalError);
                        const std::string storedPath =
                            (canonicalError ? path : canonicalPath).string();

                        if (seenPaths.insert(storedPath).second)
                        {
                            foundTracks.push_back({
                                storedPath,
                                path.stem().string()
                            });
                        }
                    }
                }

                if (error)
                {
                    std::printf(
                        "Pulse Library: Could not inspect entry in %s: %s\n",
                        root.c_str(),
                        error.message().c_str()
                    );
                    error.clear();
                }

                iterator.increment(error);
                if (error)
                {
                    std::printf(
                        "Pulse Library: Stopping scan in %s: %s\n",
                        root.c_str(),
                        error.message().c_str()
                    );
                    break;
                }
            }

            if (foundTracks.size() >= MAX_TRACKS)
            {
                std::printf(
                    "Pulse Library: Track limit reached (%zu).\n",
                    MAX_TRACKS
                );
                break;
            }
        }

        std::sort(
            foundTracks.begin(),
            foundTracks.end(),
            [](const Track& left, const Track& right)
            {
                return Lowercase(left.title) < Lowercase(right.title);
            }
        );

        std::atomic_store(
            &tracks_,
            std::make_shared<const std::vector<Track>>(
                std::move(foundTracks)
            )
        );
        std::printf(
            "Pulse Library: Found %zu WAV track(s).\n",
            GetTracks()->size()
        );
        scanning_.store(false);
    }
#endif
}
