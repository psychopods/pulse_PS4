#include "library/MusicLibrary.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <set>
#include <system_error>
#include <utility>

#ifdef PULSE_DESKTOP
#include <filesystem>
#else
#include <dirent.h>
#include <sys/stat.h>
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

#ifdef PULSE_DESKTOP
        namespace fs = std::filesystem;

        bool IsArtworkFile(const fs::path& path)
        {
            const std::string extension = Lowercase(path.extension().string());
            return extension == ".png" || extension == ".jpg" ||
                   extension == ".jpeg" || extension == ".webp" ||
                   extension == ".bmp";
        }

        fs::path FindArtworkInDirectory(
            const fs::path& directory,
            const std::vector<std::string>& names
        )
        {
            std::error_code error;
            if (!fs::is_directory(directory, error))
                return {};

            std::vector<fs::path> images;
            fs::directory_iterator iterator(
                directory,
                fs::directory_options::skip_permission_denied,
                error
            );
            const fs::directory_iterator end;

            while (iterator != end)
            {
                if (error)
                {
                    std::printf(
                        "Pulse Library: Artwork scan warning in %s: %s\n",
                        directory.string().c_str(),
                        error.message().c_str()
                    );
                    error.clear();
                    break;
                }

                if (iterator->is_regular_file(error) &&
                    !error &&
                    IsArtworkFile(iterator->path()))
                {
                    images.push_back(iterator->path());
                }
                error.clear();

                iterator.increment(error);
            }

            std::sort(images.begin(), images.end());
            for (const std::string& name : names)
            {
                const std::string key = Lowercase(name);
                for (const fs::path& image : images)
                {
                    if (Lowercase(image.stem().string()) == key)
                        return image;
                }
            }
            return {};
        }

        std::string CacheArtwork(const fs::path& source)
        {
            constexpr std::uintmax_t MAX_ARTWORK_BYTES = 20 * 1024 * 1024;
            std::error_code error;
            const std::uintmax_t size = fs::file_size(source, error);
            if (error)
            {
                std::printf(
                    "Pulse Library: Could not inspect artwork %s: %s\n",
                    source.string().c_str(),
                    error.message().c_str()
                );
                return {};
            }

            if (size == 0 || size > MAX_ARTWORK_BYTES)
            {
                std::printf(
                    "Pulse Library: Skipping artwork with unsupported size: %s\n",
                    source.string().c_str()
                );
                return {};
            }

            const fs::path canonicalSource =
                fs::weakly_canonical(source, error);
            if (error)
            {
                std::printf(
                    "Pulse Library: Could not resolve artwork path %s: %s\n",
                    source.string().c_str(),
                    error.message().c_str()
                );
                return {};
            }

            const std::string sourcePath = canonicalSource.string();
            std::uint64_t hash = 14695981039346656037ULL;
            for (unsigned char byte : sourcePath)
            {
                hash ^= byte;
                hash *= 1099511628211ULL;
            }

            char cacheName[32];
            std::snprintf(
                cacheName,
                sizeof(cacheName),
                "%016llx",
                static_cast<unsigned long long>(hash)
            );

            const fs::path cacheDirectory("assets/images/cache");
            fs::create_directories(cacheDirectory, error);
            if (error)
            {
                std::printf(
                    "Pulse Library: Could not create artwork cache: %s\n",
                    error.message().c_str()
                );
                return {};
            }

            const fs::path destination =
                cacheDirectory / (std::string(cacheName) +
                                  Lowercase(source.extension().string()));
            bool copyNeeded = !fs::exists(destination, error);
            if (error)
            {
                std::printf(
                    "Pulse Library: Could not inspect artwork cache: %s\n",
                    error.message().c_str()
                );
                return {};
            }
            error.clear();

            if (!copyNeeded)
            {
                const std::uintmax_t cachedSize =
                    fs::file_size(destination, error);
                if (error)
                {
                    std::printf(
                        "Pulse Library: Could not inspect cached artwork: %s\n",
                        error.message().c_str()
                    );
                    return {};
                }

                copyNeeded = size != cachedSize;
                const auto sourceTime = fs::last_write_time(source, error);
                if (error)
                {
                    std::printf(
                        "Pulse Library: Could not read artwork timestamp: %s\n",
                        error.message().c_str()
                    );
                    return {};
                }

                const auto cachedTime = fs::last_write_time(destination, error);
                if (error)
                {
                    std::printf(
                        "Pulse Library: Could not read cached artwork timestamp: %s\n",
                        error.message().c_str()
                    );
                    return {};
                }
                copyNeeded = copyNeeded || sourceTime > cachedTime;
            }

            if (copyNeeded)
            {
                fs::copy_file(
                    source,
                    destination,
                    fs::copy_options::overwrite_existing,
                    error
                );
                if (error)
                {
                    std::printf(
                        "Pulse Library: Could not cache artwork %s: %s\n",
                        source.string().c_str(),
                        error.message().c_str()
                    );
                    return {};
                }
            }

            return destination.string();
        }

        std::string FindAndCacheArtwork(const fs::path& audioPath)
        {
            const std::string trackName = audioPath.stem().string();
            const std::string folderName =
                audioPath.parent_path().filename().string();

            const std::vector<std::string> localNames = {
                trackName, "cover", "folder", "front", "album",
                "album-art", "albumart", folderName
            };
            fs::path artwork = FindArtworkInDirectory(
                audioPath.parent_path(),
                localNames
            );

            if (artwork.empty())
            {
                artwork = FindArtworkInDirectory(
                    "assets/images",
                    { trackName, folderName }
                );
            }

            return artwork.empty() ? std::string() : CacheArtwork(artwork);
        }
#else
        void ScanPackagedDirectory(
            const std::string& path,
            int depth,
            std::vector<Track>& tracks,
            std::set<std::string>& seenPaths
        )
        {
            constexpr std::size_t MAX_TRACKS = 2000;
            constexpr int MAX_DEPTH = 6;

            if (depth > MAX_DEPTH || tracks.size() >= MAX_TRACKS)
                return;

            DIR* directory = opendir(path.c_str());
            if (!directory)
            {
                std::printf(
                    "Pulse Library: Could not open directory: %s\n",
                    path.c_str()
                );
                return;
            }

            while (dirent* entry = readdir(directory))
            {
                if (tracks.size() >= MAX_TRACKS)
                    break;

                const std::string name(entry->d_name);
                if (name == "." || name == "..")
                    continue;

                const std::string entryPath = path + "/" + name;
                struct stat entryInfo{};
                if (lstat(entryPath.c_str(), &entryInfo) != 0)
                    continue;

                if (S_ISDIR(entryInfo.st_mode))
                {
                    ScanPackagedDirectory(
                        entryPath,
                        depth + 1,
                        tracks,
                        seenPaths
                    );
                    continue;
                }

                if (!S_ISREG(entryInfo.st_mode))
                    continue;

                const std::size_t extensionOffset = name.find_last_of('.');
                if (extensionOffset == std::string::npos)
                    continue;

                const std::string extension =
                    Lowercase(name.substr(extensionOffset));
                if (extension != ".wav" && extension != ".mp3" &&
                    extension != ".m4a")
                {
                    continue;
                }

                if (seenPaths.insert(entryPath).second)
                {
                    tracks.push_back({
                        entryPath,
                        name.substr(0, extensionOffset),
                        ""
                    });
                }

                if (tracks.size() >= MAX_TRACKS)
                {
                    std::printf(
                        "Pulse Library: Track limit reached (%zu).\n",
                        MAX_TRACKS
                    );
                    break;
                }
            }

            closedir(directory);
        }
#endif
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
        std::vector<Track> bundledTracks;
        std::set<std::string> seenPaths;
        for (const std::string& root : roots)
            ScanPackagedDirectory(root, 0, bundledTracks, seenPaths);

        std::sort(
            bundledTracks.begin(),
            bundledTracks.end(),
            [](const Track& left, const Track& right)
            {
                return Lowercase(left.title) < Lowercase(right.title);
            }
        );

        std::atomic_store(
            &tracks_,
            std::make_shared<const std::vector<Track>>(
                std::move(bundledTracks)
            )
        );
        std::printf(
            "Pulse Library: Found %zu audio track(s).\n",
            GetTracks()->size()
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

                    const std::string extension =
                        Lowercase(path.extension().string());
                    if (extension == ".wav" || extension == ".mp3" ||
                        extension == ".m4a")
                    {
                        std::error_code canonicalError;
                        const fs::path canonicalPath =
                            fs::weakly_canonical(path, canonicalError);
                        const std::string storedPath =
                            (canonicalError ? path : canonicalPath).string();

                        if (seenPaths.insert(storedPath).second)
                        {
                            const std::string artworkPath =
                                FindAndCacheArtwork(path);
                            if (!artworkPath.empty())
                            {
                                std::printf(
                                    "Pulse Library: Cached artwork for %s.\n",
                                    path.stem().string().c_str()
                                );
                            }

                            foundTracks.push_back({
                                storedPath,
                                path.stem().string(),
                                artworkPath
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
            "Pulse Library: Found %zu audio track(s).\n",
            GetTracks()->size()
        );
        scanning_.store(false);
    }
#endif
}
