#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include "ui/FontManager.h"
#include "ui/TextRenderer.h"
#include "ui/Navigation.h"
#include "audio/MusicPlayer.h"
#include "library/MusicLibrary.h"

// ============================================================
// PULSE - Native PS4 Music Player
// Graphical Foundation
// ============================================================

namespace Pulse
{
    constexpr int SCREEN_WIDTH  = 1920;
    constexpr int SCREEN_HEIGHT = 1080;

#ifdef PULSE_DESKTOP
    constexpr int WINDOW_WIDTH  = 1280;
    constexpr int WINDOW_HEIGHT = 720;
    constexpr const char* DISPLAY_FONT_PATH = "assets/fonts/Bebas-Regular.ttf";
    constexpr const char* BODY_FONT_PATH = "assets/fonts/DejaVuSans.ttf";
    constexpr const char* ICON_ASSET_DIR = "assets/icons/";
#else
    constexpr int WINDOW_WIDTH  = SCREEN_WIDTH;
    constexpr int WINDOW_HEIGHT = SCREEN_HEIGHT;
    constexpr const char* DISPLAY_FONT_PATH = "/app0/assets/fonts/Bebas-Regular.ttf";
    constexpr const char* BODY_FONT_PATH = "/app0/assets/fonts/DejaVuSans.ttf";
    constexpr const char* ICON_ASSET_DIR = "/app0/assets/icons/";
#endif

    struct Color
    {
        Uint8 r, g, b, a;
    };

    constexpr Color BACKGROUND  = { 12, 13, 20, 255 };
    constexpr Color SIDEBAR     = { 17, 18, 27, 255 };
    constexpr Color PANEL       = { 25, 26, 38, 255 };
    constexpr Color PANEL_LIGHT = { 34, 35, 50, 255 };
    constexpr Color PURPLE      = { 145, 92, 255, 255 };
    constexpr Color PURPLE_DARK = { 91, 54, 170, 255 };
    constexpr Color WHITE       = { 245, 245, 250, 255 };
    constexpr Color MUTED       = { 135, 137, 155, 255 };
    constexpr Color TRACK       = { 52, 53, 69, 255 };

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;

    struct IconSet
    {
        SDL_Texture* library = nullptr;
        SDL_Texture* playlist = nullptr;
        SDL_Texture* favorite = nullptr;
        SDL_Texture* lateNight = nullptr;
        SDL_Texture* discover = nullptr;
        SDL_Texture* previous = nullptr;
        SDL_Texture* play = nullptr;
        SDL_Texture* pause = nullptr;
        SDL_Texture* next = nullptr;
    };

    IconSet icons;
    bool imageInitCalled = false;

    struct ArtworkTexture
    {
        SDL_Texture* texture = nullptr;
        int width = 0;
        int height = 0;
    };

    ArtworkTexture currentArtwork;

    FontManager fontManager;
    TextRenderer textRenderer;
    Navigation navigation;
    MusicPlayer musicPlayer;
    MusicLibrary musicLibrary;
    int selectedTrackIndex = 0;
    int currentTrackIndex = -1;
    int trackScrollOffset = 0;
    std::string playbackMessage;

    void SetColor(Color color)
    {
        SDL_SetRenderDrawColor(
            renderer,
            color.r,
            color.g,
            color.b,
            color.a
        );
    }

    void FillRect(int x, int y, int width, int height, Color color)
    {
        SDL_Rect rect = { x, y, width, height };

        SetColor(color);
        SDL_RenderFillRect(renderer, &rect);
    }

    void DrawLine(
        int x1,
        int y1,
        int x2,
        int y2,
        Color color
    )
    {
        SetColor(color);
        SDL_RenderDrawLine(renderer, x1, y1, x2, y2);
    }

    SDL_Texture* LoadIcon(const char* filename)
    {
        const std::string path = std::string(ICON_ASSET_DIR) + filename;
        SDL_Surface* source = IMG_Load(path.c_str());
        if (!source)
        {
            std::printf(
                "Pulse: Could not load icon %s: %s\n",
                path.c_str(),
                IMG_GetError()
            );
            return nullptr;
        }

        SDL_Surface* rgba = SDL_ConvertSurfaceFormat(
            source,
            SDL_PIXELFORMAT_RGBA32,
            0
        );
        SDL_FreeSurface(source);

        if (!rgba)
        {
            std::printf(
                "Pulse: Could not convert icon %s: %s\n",
                path.c_str(),
                SDL_GetError()
            );
            return nullptr;
        }

        if (SDL_LockSurface(rgba) != 0)
        {
            std::printf(
                "Pulse: Could not lock icon %s: %s\n",
                path.c_str(),
                SDL_GetError()
            );
            SDL_FreeSurface(rgba);
            return nullptr;
        }

        for (int y = 0; y < rgba->h; ++y)
        {
            Uint32* row = reinterpret_cast<Uint32*>(
                static_cast<Uint8*>(rgba->pixels) + y * rgba->pitch
            );
            for (int x = 0; x < rgba->w; ++x)
            {
                Uint8 red, green, blue, alpha;
                SDL_GetRGBA(row[x], rgba->format, &red, &green, &blue, &alpha);
                row[x] = SDL_MapRGBA(
                    rgba->format, 255, 255, 255, alpha
                );
            }
        }
        SDL_UnlockSurface(rgba);

        SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, rgba);
        SDL_FreeSurface(rgba);

        if (!texture)
        {
            std::printf(
                "Pulse: Could not create icon texture %s: %s\n",
                path.c_str(),
                SDL_GetError()
            );
            return nullptr;
        }

        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        return texture;
    }

    void LoadIcons()
    {
        icons.library = LoadIcon("icons8-music-library-48.png");
        icons.playlist = LoadIcon("icons8-playlist-48.png");
        icons.favorite = LoadIcon("icons8-favourite-48.png");
        icons.lateNight = LoadIcon("icons8-late-night-48.png");
        icons.discover = LoadIcon("icons8-discover-48.png");
        icons.previous = LoadIcon("icons8-previous-48.png");
        icons.play = LoadIcon("icons8-play-48.png");
        icons.pause = LoadIcon("icons8-pause-48.png");
        icons.next = LoadIcon("icons8-next-48.png");
    }

    void DrawIcon(
        SDL_Texture* texture,
        int x,
        int y,
        int width,
        int height,
        Color tint
    )
    {
        if (!texture)
            return;

        SDL_SetTextureColorMod(texture, tint.r, tint.g, tint.b);
        SDL_SetTextureAlphaMod(texture, tint.a);
        SDL_Rect destination = { x, y, width, height };
        SDL_RenderCopy(renderer, texture, nullptr, &destination);
    }

    bool DrawArtwork(
        const ArtworkTexture& artwork,
        int x,
        int y,
        int width,
        int height
    )
    {
        if (!artwork.texture || artwork.width <= 0 || artwork.height <= 0)
            return false;

        SDL_Rect source = { 0, 0, artwork.width, artwork.height };
        const double targetRatio =
            static_cast<double>(width) / height;
        const double sourceRatio =
            static_cast<double>(artwork.width) / artwork.height;

        if (sourceRatio > targetRatio)
        {
            source.w = static_cast<int>(artwork.height * targetRatio);
            source.x = (artwork.width - source.w) / 2;
        }
        else
        {
            source.h = static_cast<int>(artwork.width / targetRatio);
            source.y = (artwork.height - source.h) / 2;
        }

        SDL_Rect destination = { x, y, width, height };
        SDL_RenderCopy(renderer, artwork.texture, &source, &destination);
        return true;
    }

    void LoadCurrentArtwork(const Track& track)
    {
        if (currentArtwork.texture)
        {
            SDL_DestroyTexture(currentArtwork.texture);
            currentArtwork = {};
        }

        if (track.artworkPath.empty())
            return;

        SDL_Surface* surface = IMG_Load(track.artworkPath.c_str());
        if (!surface)
        {
            std::printf(
                "Pulse: Could not load cached artwork %s: %s\n",
                track.artworkPath.c_str(),
                IMG_GetError()
            );
            return;
        }

        constexpr int MAX_ARTWORK_DIMENSION = 4096;
        if (surface->w <= 0 || surface->h <= 0 ||
            surface->w > MAX_ARTWORK_DIMENSION ||
            surface->h > MAX_ARTWORK_DIMENSION)
        {
            std::printf(
                "Pulse: Skipping artwork with unsupported dimensions: %s\n",
                track.artworkPath.c_str()
            );
            SDL_FreeSurface(surface);
            return;
        }

        currentArtwork.width = surface->w;
        currentArtwork.height = surface->h;
        currentArtwork.texture = SDL_CreateTextureFromSurface(renderer, surface);
        SDL_FreeSurface(surface);
        if (!currentArtwork.texture)
        {
            currentArtwork = {};
            std::printf(
                "Pulse: Could not create artwork texture %s: %s\n",
                track.artworkPath.c_str(),
                SDL_GetError()
            );
            return;
        }

        SDL_SetTextureBlendMode(
            currentArtwork.texture,
            SDL_BLENDMODE_BLEND
        );
    }

    void DestroyIcons()
    {
        SDL_Texture** textures[] = {
            &icons.library, &icons.playlist, &icons.favorite,
            &icons.lateNight, &icons.discover, &icons.previous,
            &icons.play, &icons.pause, &icons.next
        };

        for (SDL_Texture** texture : textures)
        {
            if (*texture)
            {
                SDL_DestroyTexture(*texture);
                *texture = nullptr;
            }
        }
    }

    void FillTriangle(
        int x1,
        int y1,
        int x2,
        int y2,
        int x3,
        int y3,
        Color color
    )
    {
        const int firstY = std::min(y1, std::min(y2, y3));
        const int lastY = std::max(y1, std::max(y2, y3));
        const int xPoints[] = { x1, x2, x3 };
        const int yPoints[] = { y1, y2, y3 };

        SetColor(color);

        for (int y = firstY; y <= lastY; ++y)
        {
            double left = static_cast<double>(SCREEN_WIDTH);
            double right = -1.0;

            for (int edge = 0; edge < 3; ++edge)
            {
                const int next = (edge + 1) % 3;
                const int edgeY1 = yPoints[edge];
                const int edgeY2 = yPoints[next];

                if (edgeY1 == edgeY2 ||
                    y < std::min(edgeY1, edgeY2) ||
                    y > std::max(edgeY1, edgeY2))
                {
                    continue;
                }

                const double amount =
                    static_cast<double>(y - edgeY1) / (edgeY2 - edgeY1);
                const double intersection =
                    xPoints[edge] + amount * (xPoints[next] - xPoints[edge]);
                left = std::min(left, intersection);
                right = std::max(right, intersection);
            }

            if (right >= left)
            {
                SDL_RenderDrawLine(
                    renderer,
                    static_cast<int>(left),
                    y,
                    static_cast<int>(right),
                    y
                );
            }
        }
    }

    void FillCircle(int centerX, int centerY, int radius, Color color)
    {
        SetColor(color);
        for (int y = -radius; y <= radius; ++y)
        {
            int halfWidth = 0;
            while ((halfWidth + 1) * (halfWidth + 1) + y * y <=
                   radius * radius)
            {
                ++halfWidth;
            }

            SDL_RenderDrawLine(
                renderer,
                centerX - halfWidth,
                centerY + y,
                centerX + halfWidth,
                centerY + y
            );
        }
    }

    void DrawHomeIcon(int x, int y, Color color)
    {
        DrawLine(x + 2, y + 11, x + 12, y + 2, color);
        DrawLine(x + 12, y + 2, x + 22, y + 11, color);
        DrawLine(x + 5, y + 10, x + 5, y + 22, color);
        DrawLine(x + 19, y + 10, x + 19, y + 22, color);
        DrawLine(x + 5, y + 22, x + 19, y + 22, color);
        DrawLine(x + 10, y + 22, x + 10, y + 15, color);
        DrawLine(x + 14, y + 22, x + 14, y + 15, color);
    }

    void DrawLibraryIcon(int x, int y, Color color)
    {
        SetColor(color);
        SDL_Rect book = { x + 2, y + 3, 20, 19 };
        SDL_RenderDrawRect(renderer, &book);
        DrawLine(x + 7, y + 4, x + 7, y + 21, color);
        DrawLine(x + 11, y + 9, x + 19, y + 9, color);
        DrawLine(x + 11, y + 13, x + 19, y + 13, color);
        DrawLine(x + 11, y + 17, x + 17, y + 17, color);
    }

    void DrawPlaylistIcon(int x, int y, Color color)
    {
        for (int row = 0; row < 3; ++row)
        {
            FillRect(x + 2, y + 4 + row * 7, 4, 4, color);
            FillRect(x + 10, y + 5 + row * 7, 12, 2, color);
        }
    }

    void DrawMusicNote(int x, int y, int size, Color color)
    {
        const int stemWidth = std::max(2, size / 10);
        const int radius = std::max(3, size / 8);

        FillRect(
            x + size * 6 / 10,
            y + size / 10,
            stemWidth,
            size * 6 / 10,
            color
        );
        FillRect(
            x + size * 8 / 10,
            y,
            stemWidth,
            size * 5 / 10,
            color
        );
        DrawLine(
            x + size * 6 / 10,
            y + size / 10,
            x + size * 9 / 10,
            y + size * 2 / 10,
            color
        );
        DrawLine(
            x + size * 8 / 10,
            y,
            x + size * 11 / 10,
            y + size / 10,
            color
        );
        FillCircle(
            x + size * 4 / 10,
            y + size * 7 / 10,
            radius,
            color
        );
        FillCircle(
            x + size * 7 / 10,
            y + size * 6 / 10,
            radius,
            color
        );
    }

    void DrawStarIcon(int x, int y, Color color)
    {
        const int points[10][2] = {
            {12, 1}, {15, 8}, {23, 9}, {17, 14}, {19, 22},
            {12, 18}, {5, 22}, {7, 14}, {1, 9}, {9, 8}
        };
        for (int i = 0; i < 10; ++i)
        {
            const int next = (i + 1) % 10;
            DrawLine(
                x + points[i][0], y + points[i][1],
                x + points[next][0], y + points[next][1],
                color
            );
        }
    }

    void DrawMoonIcon(int x, int y, Color color)
    {
        FillCircle(x + 12, y + 12, 10, color);
        FillCircle(x + 17, y + 8, 9, SIDEBAR);
    }

    void DrawSparkleIcon(int x, int y, Color color)
    {
        DrawLine(x + 12, y + 1, x + 12, y + 23, color);
        DrawLine(x + 1, y + 12, x + 23, y + 12, color);
        DrawLine(x + 4, y + 4, x + 20, y + 20, color);
        DrawLine(x + 20, y + 4, x + 4, y + 20, color);
    }

    bool Initialize(const std::vector<std::string>& musicRoots)
    {
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK) != 0)
        {
            std::printf("Pulse: SDL initialization failed: %s\n",
                        SDL_GetError());
            return false;
        }

        window = SDL_CreateWindow(
            "Pulse",
            SDL_WINDOWPOS_UNDEFINED,
            SDL_WINDOWPOS_UNDEFINED,
            WINDOW_WIDTH,
            WINDOW_HEIGHT,
            SDL_WINDOW_SHOWN
        );

        if (!window)
        {
            std::printf("Pulse: Window creation failed: %s\n",
                        SDL_GetError());
            return false;
        }

        SDL_Surface* surface = SDL_GetWindowSurface(window);

        if (!surface)
        {
            std::printf("Pulse: Window surface failed: %s\n",
                        SDL_GetError());
            return false;
        }

        renderer = SDL_CreateSoftwareRenderer(surface);

        if (!renderer)
        {
            std::printf("Pulse: Renderer creation failed: %s\n",
                        SDL_GetError());
            return false;
        }

#ifdef PULSE_DESKTOP
        if (SDL_RenderSetLogicalSize(renderer, SCREEN_WIDTH, SCREEN_HEIGHT) != 0)
        {
            std::printf("Pulse: Logical display sizing failed: %s\n",
                        SDL_GetError());
            return false;
        }
#endif

        const int imageFlags =
            IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG | IMG_INIT_WEBP);
        imageInitCalled = true;
        if ((imageFlags & IMG_INIT_PNG) != IMG_INIT_PNG)
        {
            std::printf(
                "Pulse: SDL2_image PNG support unavailable: %s\n",
                IMG_GetError()
            );
        }
        LoadIcons();

        navigation.Initialize();

        if (!fontManager.Initialize(
                DISPLAY_FONT_PATH,
                BODY_FONT_PATH))
        {
            std::printf("Pulse: Font initialization failed.\n");
            return false;
        }

        if (!textRenderer.Initialize(renderer, &fontManager))
        {
            std::printf("Pulse: Text renderer initialization failed.\n");
            return false;
        }

        if (!musicPlayer.Initialize())
        {
            std::printf("Pulse: Music player initialization failed.\n");
            return false;
        }

        if (!musicLibrary.Scan(musicRoots))
            playbackMessage = "Could not start music scan";

        std::printf("Pulse: SDL2 initialized successfully.\n");

        return true;
    }

    void MoveTrackSelection(int direction)
    {
        const auto tracks = musicLibrary.GetTracks();
        if (tracks->empty())
            return;

        const int lastIndex = static_cast<int>(tracks->size()) - 1;
        selectedTrackIndex = std::max(
            0,
            std::min(lastIndex, selectedTrackIndex + direction)
        );

        constexpr int VISIBLE_TRACKS = 6;
        if (selectedTrackIndex < trackScrollOffset)
            trackScrollOffset = selectedTrackIndex;
        else if (selectedTrackIndex >= trackScrollOffset + VISIBLE_TRACKS)
            trackScrollOffset = selectedTrackIndex - VISIBLE_TRACKS + 1;
    }

    void PlayTrack(int index)
    {
        const auto tracks = musicLibrary.GetTracks();
        if (index < 0 || index >= static_cast<int>(tracks->size()))
        {
            playbackMessage = "No supported audio tracks found";
            return;
        }

        if (!musicPlayer.LoadAudio((*tracks)[index].path.c_str()))
        {
            playbackMessage = "Could not load selected audio";
            return;
        }

        currentTrackIndex = index;
        selectedTrackIndex = index;
        LoadCurrentArtwork((*tracks)[index]);
        playbackMessage.clear();
        musicPlayer.Play();
    }

    void PlayRelativeTrack(int direction)
    {
        const auto tracks = musicLibrary.GetTracks();
        if (tracks->empty())
            return;

        int nextIndex = currentTrackIndex;
        if (nextIndex < 0)
            nextIndex = selectedTrackIndex;
        else
            nextIndex = (nextIndex + direction +
                         static_cast<int>(tracks->size())) %
                        static_cast<int>(tracks->size());

        PlayTrack(nextIndex);
    }

    void TogglePlayback()
    {
        if (musicPlayer.IsPlaying())
            musicPlayer.Pause();
        else if (currentTrackIndex >= 0)
            musicPlayer.Play();
        else
            PlayTrack(selectedTrackIndex);
    }

    void DrawSidebar()
    {
        // Sidebar background
        FillRect(0, 0, 300, 930, SIDEBAR);

        textRenderer.DrawText(
            "PULSE", 75, 43, FontRole::Display, 46,
            SDL_Color{245, 245, 250, 255}
        );

        textRenderer.DrawText(
            "YOUR MUSIC SPACE", 76, 91, FontRole::Body, 10,
            SDL_Color{135, 137, 155, 255}
        );

        // Brand accent
        FillRect(45, 48, 7, 42, PURPLE);

        // Navigation selection
        const int selectedY = 170 + navigation.GetSelectedIndex() * 77;
        FillRect(25, selectedY, 250, 58, PANEL_LIGHT);
        FillRect(25, selectedY, 5, 58, PURPLE);

        const int selected = navigation.GetSelectedIndex();
        DrawHomeIcon(48, 185, selected == 0 ? PURPLE : MUTED);
        if (icons.library)
            DrawIcon(icons.library, 48, 262, 24, 24,
                     selected == 1 ? PURPLE : MUTED);
        else
            DrawLibraryIcon(48, 262, selected == 1 ? PURPLE : MUTED);

        if (icons.playlist)
            DrawIcon(icons.playlist, 48, 339, 24, 24,
                     selected == 2 ? PURPLE : MUTED);
        else
            DrawPlaylistIcon(48, 339, selected == 2 ? PURPLE : MUTED);

        textRenderer.DrawText(
            "Home", 90, 184, FontRole::Body, 19,
            SDL_Color{245, 245, 250, 255}
        );

        textRenderer.DrawText(
            "Your Library", 90, 261, FontRole::Body, 19,
            SDL_Color{135, 137, 155, 255}
        );

        textRenderer.DrawText(
            "Playlists", 90, 338, FontRole::Body, 19,
            SDL_Color{135, 137, 155, 255}
        );

        // Sidebar separator
        DrawLine(35, 430, 265, 430, TRACK);

        // Playlist entries
        if (icons.favorite)
            DrawIcon(icons.favorite, 46, 476, 24, 24, PURPLE);
        else
            DrawStarIcon(46, 476, PURPLE);
        if (icons.lateNight)
            DrawIcon(icons.lateNight, 46, 528, 24, 24, PURPLE);
        else
            DrawMoonIcon(46, 528, PURPLE);
        if (icons.discover)
            DrawIcon(icons.discover, 46, 580, 24, 24, PURPLE);
        else
            DrawSparkleIcon(46, 580, PURPLE);

        textRenderer.DrawText(
            "YOUR COLLECTION", 42, 448, FontRole::Body, 11,
            SDL_Color{135, 137, 155, 255}
        );

        textRenderer.DrawText(
            "Favorites", 82, 477, FontRole::Body, 15,
            SDL_Color{190, 190, 205, 255}
        );

        textRenderer.DrawText(
            "Late Night", 82, 529, FontRole::Body, 15,
            SDL_Color{190, 190, 205, 255}
        );

        textRenderer.DrawText(
            "Discover", 82, 581, FontRole::Body, 15,
            SDL_Color{190, 190, 205, 255}
        );
    }

    void DrawMainContent()
    {
        // Main background
        FillRect(300, 0, 1620, 930, BACKGROUND);

        // Header area
        FillRect(350, 45, 420, 54, PANEL);

        textRenderer.DrawText(
            "GOOD EVENING", 375, 58, FontRole::Body, 15,
            SDL_Color{135, 137, 155, 255}
        );

        // Featured section
        FillRect(350, 155, 1515, 430, PANEL);

        if (!DrawArtwork(currentArtwork, 405, 205, 330, 330))
        {
            FillRect(405, 205, 330, 330, PURPLE_DARK);
            FillRect(430, 230, 280, 280, PURPLE);
            FillRect(470, 270, 200, 200, PURPLE_DARK);
            FillRect(510, 310, 120, 120, PURPLE);
            DrawMusicNote(543, 335, 65, WHITE);
        }

        // Featured content
        textRenderer.DrawText(
            "YOUR MUSIC", 790, 235, FontRole::Body, 13,
            SDL_Color{190, 160, 255, 255}
        );

        textRenderer.DrawText(
            "LOCAL", 790, 267, FontRole::Display, 54,
            SDL_Color{245, 245, 250, 255}
        );

        textRenderer.DrawText(
            "LIBRARY", 790, 318, FontRole::Display, 54,
            SDL_Color{245, 245, 250, 255}
        );

        textRenderer.DrawText(
            "Browse and play WAV, MP3, or M4A music from your device.", 790, 390,
            FontRole::Body, 17,
            SDL_Color{175, 177, 192, 255}
        );

        // Featured action
        FillRect(790, 445, 175, 58, PURPLE);

        textRenderer.DrawText(
            "OPEN LIBRARY", 805, 462, FontRole::Body, 17,
            SDL_Color{255, 255, 255, 255}
        );

        // Recently discovered tracks
        textRenderer.DrawText(
            "IN YOUR LIBRARY", 350, 635, FontRole::Display, 30,
            SDL_Color{245, 245, 250, 255}
        );

        const auto tracks = musicLibrary.GetTracks();
        const int cardCount = std::min(5, static_cast<int>(tracks->size()));
        for (int i = 0; i < cardCount; ++i)
        {
            const int x = 350 + (i * 300);

            FillRect(x, 700, 245, 155, PANEL);

            if (i == currentTrackIndex && currentArtwork.texture)
                DrawArtwork(currentArtwork, x + 15, 715, 110, 110);
            else
            {
                FillRect(
                    x + 15,
                    715,
                    110,
                    110,
                    i % 2 == 0 ? PURPLE_DARK : PANEL_LIGHT
                );
                DrawMusicNote(x + 48, 741, 42, WHITE);
            }

            textRenderer.DrawText(
                (*tracks)[i].title.c_str(), x + 140, 735, FontRole::Body, 14,
                SDL_Color{245, 245, 250, 255}
            );

            textRenderer.DrawText(
                "LOCAL AUDIO", x + 140, 761, FontRole::Body, 11,
                SDL_Color{135, 137, 155, 255}
            );
        }

        if (musicLibrary.IsScanning())
        {
            textRenderer.DrawText(
                "Scanning music folders...", 350, 672, FontRole::Body, 14,
                SDL_Color{135, 137, 155, 255}
            );
        }
        else if (tracks->empty())
        {
            textRenderer.DrawText(
#ifdef PULSE_DESKTOP
                "No supported audio files found. Add music to your Music folder.",
#else
                "No supported audio files found. Add music to /data/music.",
#endif
                350, 700, FontRole::Body, 15,
                SDL_Color{135, 137, 155, 255}
            );
        }
    }

    void DrawSecondaryScreen()
    {
        FillRect(300, 0, 1620, 930, BACKGROUND);

        const Screen screen = navigation.GetActiveScreen();

        if (screen == Screen::Library)
        {
            textRenderer.DrawText(
                "YOUR LIBRARY", 350, 65, FontRole::Display, 48,
                SDL_Color{245, 245, 250, 255}
            );

            textRenderer.DrawText(
                "Select a WAV, MP3, or M4A track and press Enter or click to play.",
                350, 125,
                FontRole::Body, 17,
                SDL_Color{135, 137, 155, 255}
            );

            const auto tracks = musicLibrary.GetTracks();
            char countText[48];
            std::snprintf(
                countText,
                sizeof(countText),
                "%zu AUDIO TRACK(S)",
                tracks->size()
            );
            textRenderer.DrawText(
                countText, 350, 165, FontRole::Body, 12,
                SDL_Color{135, 137, 155, 255}
            );

            if (musicLibrary.IsScanning())
            {
                textRenderer.DrawText(
                    "Scanning music folders...", 350, 225,
                    FontRole::Body, 18,
                    SDL_Color{135, 137, 155, 255}
                );
            }
            else if (tracks->empty())
            {
                textRenderer.DrawText(
#ifdef PULSE_DESKTOP
                    "No supported audio files found. Place music in your Music folder.",
#else
                    "No supported audio files found. Place music in /data/music.",
#endif
                    350, 225, FontRole::Body, 18,
                    SDL_Color{135, 137, 155, 255}
                );
            }

            constexpr int VISIBLE_TRACKS = 6;
            const int visibleCount = std::min(
                VISIBLE_TRACKS,
                std::max(0, static_cast<int>(tracks->size()) - trackScrollOffset)
            );

            for (int row = 0; row < visibleCount; ++row)
            {
                const int index = trackScrollOffset + row;
                const int y = 205 + row * 104;
                const bool selected = index == selectedTrackIndex;
                const bool current = index == currentTrackIndex;

                FillRect(350, y, 1480, 88, selected ? PANEL_LIGHT : PANEL);
                if (selected)
                    FillRect(350, y, 5, 88, PURPLE);
                if (current && currentArtwork.texture)
                    DrawArtwork(currentArtwork, 370, y + 14, 60, 60);
                else
                {
                    FillRect(
                        370, y + 14, 60, 60,
                        current ? PURPLE_DARK : PANEL_LIGHT
                    );
                    DrawMusicNote(387, y + 28, 27, current ? WHITE : PURPLE);
                }

                textRenderer.DrawText(
                    (*tracks)[index].title.c_str(), 455, y + 17,
                    FontRole::Body, 18,
                    SDL_Color{245, 245, 250, 255}
                );

                textRenderer.DrawText(
                    current ? (musicPlayer.IsPlaying() ? "NOW PLAYING" : "PAUSED")
                            : "LOCAL AUDIO",
                    455, y + 47, FontRole::Body, 13,
                    SDL_Color{135, 137, 155, 255}
                );

                if (current)
                {
                    char durationText[16];
                    const int duration =
                        static_cast<int>(musicPlayer.GetDurationSeconds());
                    std::snprintf(
                        durationText, sizeof(durationText), "%02d:%02d",
                        duration / 60, duration % 60
                    );
                    textRenderer.DrawText(
                        durationText, 1740, y + 29, FontRole::Body, 14,
                        SDL_Color{135, 137, 155, 255}
                    );
                }
            }
        }
        else if (screen == Screen::Playlists)
        {
            textRenderer.DrawText(
                "PLAYLISTS", 350, 65, FontRole::Display, 48,
                SDL_Color{245, 245, 250, 255}
            );

            textRenderer.DrawText(
                "Playlist management is not available yet.", 350, 125,
                FontRole::Body, 17,
                SDL_Color{135, 137, 155, 255}
            );
        }
    }

    void DrawNowPlaying()
    {
        // Player background
        FillRect(0, 930, SCREEN_WIDTH, 150, SIDEBAR);

        DrawLine(
            0, 930,
            SCREEN_WIDTH, 930,
            TRACK
        );

        // Track artwork
        if (!DrawArtwork(currentArtwork, 35, 965, 80, 80))
        {
            FillRect(35, 965, 80, 80, PURPLE_DARK);
            FillRect(48, 978, 54, 54, PURPLE);
            DrawMusicNote(60, 986, 35, WHITE);
        }

        // Track information
        const bool isPlaying = musicPlayer.IsPlaying();
        const double position = musicPlayer.GetPositionSeconds();
        const double duration = musicPlayer.GetDurationSeconds();

        const auto tracks = musicLibrary.GetTracks();
        const char* title = "Nothing Playing";
        const char* subtitle = playbackMessage.empty()
            ? "Choose a track from Your Library"
            : playbackMessage.c_str();

        if (currentTrackIndex >= 0 &&
            currentTrackIndex < static_cast<int>(tracks->size()))
        {
            title = (*tracks)[currentTrackIndex].title.c_str();
            subtitle = isPlaying ? "Playing" : "Paused or stopped";
        }

        textRenderer.DrawText(
            title,
            140, 977, FontRole::Body, 16,
            SDL_Color{245, 245, 250, 255}
        );

        textRenderer.DrawText(
            subtitle,
            140, 1005, FontRole::Body, 12,
            SDL_Color{135, 137, 155, 255}
        );

        // Previous / Play / Next controls
        if (icons.previous)
            DrawIcon(icons.previous, 850, 978, 32, 32, MUTED);
        else
        {
            FillTriangle(858, 994, 871, 982, 871, 1006, MUTED);
            FillRect(874, 982, 4, 24, MUTED);
        }

        FillRect(930, 966, 58, 58, PURPLE);
        if (isPlaying && icons.pause)
        {
            DrawIcon(icons.pause, 940, 976, 38, 38, WHITE);
        }
        else if (!isPlaying && icons.play)
        {
            DrawIcon(icons.play, 940, 976, 38, 38, WHITE);
        }
        else if (isPlaying)
        {
            FillRect(948, 980, 8, 30, WHITE);
            FillRect(963, 980, 8, 30, WHITE);
        }
        else
        {
            FillTriangle(950, 980, 950, 1010, 976, 995, WHITE);
        }
        if (icons.next)
            DrawIcon(icons.next, 1031, 978, 32, 32, MUTED);
        else
        {
            FillRect(1037, 982, 4, 24, MUTED);
            FillTriangle(1045, 982, 1045, 1006, 1058, 994, MUTED);
        }

        // Progress bar
        FillRect(580, 1050, 760, 8, TRACK);

        int progressWidth = 0;
        if (duration > 0.0)
        {
            progressWidth = static_cast<int>((position / duration) * 760.0);
            progressWidth = std::max(0, std::min(760, progressWidth));
        }

        if (progressWidth > 0)
            FillRect(580, 1050, progressWidth, 8, PURPLE);

        char elapsedText[16] = "--:--";
        char durationText[16] = "--:--";
        if (duration > 0.0)
        {
            std::snprintf(elapsedText, sizeof(elapsedText), "%02d:%02d",
                          static_cast<int>(position) / 60,
                          static_cast<int>(position) % 60);
            std::snprintf(durationText, sizeof(durationText), "%02d:%02d",
                          static_cast<int>(duration) / 60,
                          static_cast<int>(duration) % 60);
        }

        textRenderer.DrawText(
            elapsedText, 580, 1017, FontRole::Body, 18,
            SDL_Color{245, 245, 250, 255}
        );

        textRenderer.DrawText(
            durationText, 1278, 1017, FontRole::Body, 18,
            SDL_Color{245, 245, 250, 255}
        );

    }

    void Render()
    {
        SetColor(BACKGROUND);
        SDL_RenderClear(renderer);

        DrawSidebar();

        if (navigation.GetActiveScreen() == Screen::Home)
            DrawMainContent();
        else
            DrawSecondaryScreen();

        DrawNowPlaying();

        SDL_RenderPresent(renderer);
        SDL_UpdateWindowSurface(window);
    }

    void Shutdown()
    {
        musicLibrary.Shutdown();
        musicPlayer.Shutdown();
        navigation.Shutdown();
        textRenderer.Shutdown();
        fontManager.Shutdown();
        if (currentArtwork.texture)
        {
            SDL_DestroyTexture(currentArtwork.texture);
            currentArtwork = {};
        }
        DestroyIcons();

        if (imageInitCalled)
        {
            IMG_Quit();
            imageInitCalled = false;
        }

        if (renderer)
        {
            SDL_DestroyRenderer(renderer);
            renderer = nullptr;
        }

        if (window)
        {
            SDL_DestroyWindow(window);
            window = nullptr;
        }

        SDL_Quit();
    }

    void HandleMouseClick(const SDL_MouseButtonEvent& button)
    {
        int x = button.x;
        int y = button.y;

#ifdef PULSE_DESKTOP
        float logicalX = 0.0f;
        float logicalY = 0.0f;
        SDL_RenderWindowToLogical(
            renderer, button.x, button.y, &logicalX, &logicalY
        );
        x = static_cast<int>(logicalX);
        y = static_cast<int>(logicalY);
#endif

        if (x < 300 && y >= 150 && y < 390)
        {
            const int index = (y - 150) / 77;
            if (index >= 0 && index <= 2)
                navigation.SetActiveScreen(static_cast<Screen>(index));
            return;
        }

        if (y >= 966 && y <= 1030)
        {
            if (x >= 930 && x <= 990)
                TogglePlayback();
            else if (x >= 820 && x < 930)
                PlayRelativeTrack(-1);
            else if (x > 990 && x <= 1090)
                PlayRelativeTrack(1);
            return;
        }

        if (navigation.GetActiveScreen() == Screen::Library &&
            x >= 350 && x <= 1830 &&
            y >= 205 && y < 205 + 6 * 104)
        {
            const int row = (y - 205) / 104;
            const int index = trackScrollOffset + row;
            if (index < static_cast<int>(musicLibrary.GetTracks()->size()))
                PlayTrack(index);
        }
        else if (navigation.GetActiveScreen() == Screen::Home &&
                 y >= 445 && y <= 505 && x >= 790 && x <= 970)
        {
            navigation.SetActiveScreen(Screen::Library);
        }
        else if (navigation.GetActiveScreen() == Screen::Home &&
                 x >= 350 && y >= 700 && y < 855)
        {
            const int card = (x - 350) / 300;
            const int cardX = 350 + card * 300;
            if (card >= 0 && card < 5 &&
                x >= cardX && x < cardX + 245)
                PlayTrack(card);
        }
    }

    void HandleEvent(SDL_Event& event)
    {
        if (event.type == SDL_MOUSEBUTTONDOWN &&
            event.button.button == SDL_BUTTON_LEFT)
        {
            HandleMouseClick(event.button);
            return;
        }

        if (event.type == SDL_KEYDOWN)
        {
            const SDL_Keycode key = event.key.keysym.sym;
            const bool inLibrary = navigation.GetActiveScreen() == Screen::Library;

            switch (key)
            {
                case SDLK_UP:
                    if (inLibrary)
                        MoveTrackSelection(-1);
                    else
                        navigation.HandleEvent(&event);
                    return;
                case SDLK_DOWN:
                    if (inLibrary)
                        MoveTrackSelection(1);
                    else
                        navigation.HandleEvent(&event);
                    return;
                case SDLK_RETURN:
                    if (inLibrary)
                        PlayTrack(selectedTrackIndex);
                    else
                        navigation.HandleEvent(&event);
                    return;
                case SDLK_SPACE:
                case SDLK_p:
                    TogglePlayback();
                    return;
                case SDLK_s:
                    musicPlayer.Stop();
                    return;
                case SDLK_n:
                    PlayRelativeTrack(1);
                    return;
                case SDLK_b:
                    PlayRelativeTrack(-1);
                    return;
                case SDLK_1:
                    navigation.SetActiveScreen(Screen::Home);
                    return;
                case SDLK_2:
                    navigation.SetActiveScreen(Screen::Library);
                    return;
                case SDLK_3:
                    navigation.SetActiveScreen(Screen::Playlists);
                    return;
                default:
                    navigation.HandleEvent(&event);
                    return;
            }
        }

        if (event.type == SDL_JOYHATMOTION &&
            navigation.GetActiveScreen() == Screen::Library)
        {
            if (event.jhat.value & SDL_HAT_UP)
                MoveTrackSelection(-1);
            else if (event.jhat.value & SDL_HAT_DOWN)
                MoveTrackSelection(1);
            return;
        }

        if (event.type == SDL_JOYBUTTONDOWN &&
            event.jbutton.button == 0 &&
            navigation.GetActiveScreen() == Screen::Library)
        {
            PlayTrack(selectedTrackIndex);
        }

        navigation.HandleEvent(&event);
    }
}

int main(int argc, char* argv[])
{
    setvbuf(stdout, nullptr, _IONBF, 0);

    std::printf("================================\n");
    std::printf("       PULSE MUSIC PLAYER       \n");
    std::printf("================================\n");

    std::vector<std::string> musicRoots;
#ifdef PULSE_DESKTOP
    musicRoots.push_back("assets/audio");
    const char* home = std::getenv("HOME");
    if (home && *home)
        musicRoots.push_back(std::string(home) + "/Music");

    for (int i = 1; i < argc; ++i)
        musicRoots.emplace_back(argv[i]);
#else
    (void)argc;
    (void)argv;
    musicRoots.push_back("/app0/assets/audio");
    musicRoots.push_back("/data/music");
#endif

    if (!Pulse::Initialize(musicRoots))
    {
        Pulse::Shutdown();
        return 1;
    }

    bool running = true;

    while (running)
    {
        SDL_Event event;

        while (SDL_PollEvent(&event))
        {
            if (event.type == SDL_QUIT)
            {
                running = false;
            }
            else
                Pulse::HandleEvent(event);
        }

        Pulse::Render();

        SDL_Delay(16);
    }

    Pulse::Shutdown();

    return 0;
}
