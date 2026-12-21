#pragma once

#include <SDL2/SDL.h>

namespace Pulse
{
    enum class Screen
    {
        Home = 0,
        Library,
        Playlists
    };

    class Navigation
    {
    public:
        Navigation();
        ~Navigation();

        Navigation(const Navigation&) = delete;
        Navigation& operator=(const Navigation&) = delete;

        bool Initialize();
        void Shutdown();

        int HandleEvent(SDL_Event* event);
        void SetActiveScreen(Screen screen);
        int GetSelectedIndex() const;
        Screen GetActiveScreen() const;

    private:
        void MoveSelection(int direction);
        void ActivateSelection();
        void GoHome();

        SDL_Joystick* joystick_;

        int selectedIndex_;
        Screen activeScreen_;

        int lastAxisY_;
        bool initialized_;
    };
}
