#include <cstdio>
#include <cstdlib>

#include <SDL2/SDL.h>
#include "ui/FontManager.h"
#include "ui/TextRenderer.h"
#include "ui/Navigation.h"
#include "audio/MusicPlayer.h"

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
    constexpr const char* TEST_WAV_PATH = "assets/audio/test.wav";
#else
    constexpr int WINDOW_WIDTH  = SCREEN_WIDTH;
    constexpr int WINDOW_HEIGHT = SCREEN_HEIGHT;
    constexpr const char* DISPLAY_FONT_PATH = "/app0/assets/fonts/Bebas-Regular.ttf";
    constexpr const char* BODY_FONT_PATH = "/app0/assets/fonts/DejaVuSans.ttf";
    constexpr const char* TEST_WAV_PATH = "/app0/assets/audio/test.wav";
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

    FontManager fontManager;
    TextRenderer textRenderer;
    Navigation navigation;
    MusicPlayer musicPlayer;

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

    bool Initialize()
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

        musicPlayer.LoadWav(TEST_WAV_PATH);

        std::printf("Pulse: SDL2 initialized successfully.\n");

        return true;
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

        // Navigation icons
        FillRect(48, 187, 24, 24, PURPLE);
        FillRect(48, 264, 24, 24, MUTED);
        FillRect(48, 341, 24, 24, MUTED);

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
        FillRect(48, 478, 20, 20, PURPLE_DARK);
        FillRect(48, 530, 20, 20, PURPLE_DARK);
        FillRect(48, 582, 20, 20, PURPLE_DARK);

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

        // Featured album artwork placeholder
        FillRect(405, 205, 330, 330, PURPLE_DARK);
        FillRect(430, 230, 280, 280, PURPLE);

        // Artwork inner detail
        FillRect(470, 270, 200, 200, PURPLE_DARK);
        FillRect(510, 310, 120, 120, PURPLE);

        // Featured content
        textRenderer.DrawText(
            "FEATURED MIX", 790, 235, FontRole::Body, 13,
            SDL_Color{190, 160, 255, 255}
        );

        textRenderer.DrawText(
            "MIDNIGHT", 790, 267, FontRole::Display, 54,
            SDL_Color{245, 245, 250, 255}
        );

        textRenderer.DrawText(
            "FREQUENCIES", 790, 318, FontRole::Display, 54,
            SDL_Color{245, 245, 250, 255}
        );

        textRenderer.DrawText(
            "A collection for the hours after dark.", 790, 390,
            FontRole::Body, 17,
            SDL_Color{175, 177, 192, 255}
        );

        // Featured action
        FillRect(790, 445, 175, 58, PURPLE);

        textRenderer.DrawText(
            "PLAY MIX", 828, 462, FontRole::Body, 17,
            SDL_Color{255, 255, 255, 255}
        );

        // Recently played section
        textRenderer.DrawText(
            "RECENTLY PLAYED", 350, 635, FontRole::Display, 30,
            SDL_Color{245, 245, 250, 255}
        );

        // Album cards
        for (int i = 0; i < 5; ++i)
        {
            int x = 350 + (i * 300);

            FillRect(x, 700, 245, 155, PANEL);

            FillRect(
                x + 15,
                715,
                110,
                110,
                i % 2 == 0 ? PURPLE_DARK : PANEL_LIGHT
            );

            static const char* titles[] = {
                "After Hours", "Blue Horizon", "Eclipse",
                "Slow Motion", "New Energy"
            };

            static const char* artists[] = {
                "The Weeknd", "Various Artists", "Ambient",
                "Electronic", "Various Artists"
            };

            textRenderer.DrawText(
                titles[i], x + 140, 735, FontRole::Body, 14,
                SDL_Color{245, 245, 250, 255}
            );

            textRenderer.DrawText(
                artists[i], x + 140, 761, FontRole::Body, 11,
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
                "Your music, all in one place.", 350, 125,
                FontRole::Body, 17,
                SDL_Color{135, 137, 155, 255}
            );

            const char* tracks[] = {
                "Blinding Lights",
                "Save Your Tears",
                "Starboy",
                "Die For You",
                "The Hills"
            };

            const char* artists[] = {
                "The Weeknd",
                "The Weeknd",
                "The Weeknd",
                "The Weeknd",
                "The Weeknd"
            };

            for (int i = 0; i < 5; ++i)
            {
                const int y = 205 + i * 112;

                FillRect(350, y, 1480, 88, PANEL);
                FillRect(
                    370, y + 14, 60, 60,
                    i % 2 == 0 ? PURPLE_DARK : PANEL_LIGHT
                );

                textRenderer.DrawText(
                    tracks[i], 455, y + 17, FontRole::Body, 18,
                    SDL_Color{245, 245, 250, 255}
                );

                textRenderer.DrawText(
                    artists[i], 455, y + 47, FontRole::Body, 13,
                    SDL_Color{135, 137, 155, 255}
                );

                textRenderer.DrawText(
                    "03:20", 1740, y + 29, FontRole::Body, 14,
                    SDL_Color{135, 137, 155, 255}
                );
            }
        }
        else if (screen == Screen::Playlists)
        {
            textRenderer.DrawText(
                "PLAYLISTS", 350, 65, FontRole::Display, 48,
                SDL_Color{245, 245, 250, 255}
            );

            textRenderer.DrawText(
                "Collections for every moment.", 350, 125,
                FontRole::Body, 17,
                SDL_Color{135, 137, 155, 255}
            );

            const char* names[] = {
                "Favorites",
                "Late Night",
                "Discover",
                "Focus",
                "Weekend"
            };

            for (int i = 0; i < 5; ++i)
            {
                const int x = 350 + (i % 3) * 320;
                const int y = 205 + (i / 3) * 300;

                FillRect(x, y, 285, 255, PANEL);
                FillRect(
                    x + 20, y + 20, 245, 165,
                    i % 2 == 0 ? PURPLE_DARK : PANEL_LIGHT
                );

                FillRect(
                    x + 75, y + 75, 135, 55, PURPLE
                );

                textRenderer.DrawText(
                    names[i], x + 20, y + 198,
                    FontRole::Body, 19,
                    SDL_Color{245, 245, 250, 255}
                );
            }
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

        // Track artwork placeholder
        FillRect(35, 965, 80, 80, PURPLE_DARK);
        FillRect(48, 978, 54, 54, PURPLE);

        // Track information
        const bool isPlaying = musicPlayer.IsPlaying();
        const double position = musicPlayer.GetPositionSeconds();
        const double duration = musicPlayer.GetDurationSeconds();
        const bool hasTrack = duration > 0.0;

        textRenderer.DrawText(
            hasTrack ? (isPlaying ? "Test Tone - Playing" : "Test Tone - Ready") : "Nothing Playing",
            140, 977, FontRole::Body, 16,
            SDL_Color{245, 245, 250, 255}
        );

        textRenderer.DrawText(
            hasTrack ? "Pulse Test Audio" : "Load a WAV to begin",
            140, 1005, FontRole::Body, 12,
            SDL_Color{135, 137, 155, 255}
        );

        // Previous / Play / Next controls
        FillRect(850, 978, 32, 32, MUTED);
        FillRect(930, 966, 58, 58, PURPLE);
        FillRect(1035, 978, 32, 32, MUTED);

        // Progress bar
        FillRect(580, 1050, 760, 5, TRACK);

        int progressWidth = 0;
        if (duration > 0.0)
            progressWidth = static_cast<int>((position / duration) * 760.0);

        if (progressWidth > 760)
            progressWidth = 760;

        if (progressWidth > 0)
            FillRect(580, 1050, progressWidth, 5, PURPLE);

        char elapsedText[16];
        char durationText[16];
        std::snprintf(elapsedText, sizeof(elapsedText), "%02d:%02d",
                      static_cast<int>(position) / 60,
                      static_cast<int>(position) % 60);
        std::snprintf(durationText, sizeof(durationText), "%02d:%02d",
                      static_cast<int>(duration) / 60,
                      static_cast<int>(duration) % 60);

        textRenderer.DrawText(
            elapsedText, 580, 1028, FontRole::Body, 12,
            SDL_Color{135, 137, 155, 255}
        );

        textRenderer.DrawText(
            durationText, 1298, 1028, FontRole::Body, 12,
            SDL_Color{135, 137, 155, 255}
        );

        // Volume placeholder
        FillRect(1640, 990, 160, 6, TRACK);
        FillRect(1640, 990, 95, 6, PURPLE);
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
        musicPlayer.Shutdown();
        navigation.Shutdown();
        textRenderer.Shutdown();
        fontManager.Shutdown();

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
}

int main(int argc, char* argv[])
{
    (void)argc;
    (void)argv;

    setvbuf(stdout, nullptr, _IONBF, 0);

    std::printf("================================\n");
    std::printf("       PULSE MUSIC PLAYER       \n");
    std::printf("================================\n");

    if (!Pulse::Initialize())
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
            else if (event.type == SDL_KEYDOWN)
            {
                if (event.key.keysym.sym == SDLK_p)
                {
                    if (Pulse::musicPlayer.IsPlaying())
                        Pulse::musicPlayer.Pause();
                    else
                        Pulse::musicPlayer.Play();
                }
                else if (event.key.keysym.sym == SDLK_s)
                {
                    Pulse::musicPlayer.Stop();
                }
            }
        }

        Pulse::Render();

        SDL_Delay(16);
    }

    Pulse::Shutdown();

    return 0;
}
