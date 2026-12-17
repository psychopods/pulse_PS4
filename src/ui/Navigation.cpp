#include "ui/Navigation.h"

#include <cstdio>

namespace Pulse
{
    Navigation::Navigation()
        : joystick_(nullptr),
          selectedIndex_(0),
          activeScreen_(Screen::Home),
          lastAxisY_(0),
          initialized_(false)
    {
    }

    Navigation::~Navigation()
    {
        Shutdown();
    }

    bool Navigation::Initialize()
    {
        if (initialized_)
            return true;

        SDL_JoystickEventState(SDL_ENABLE);

        if (SDL_NumJoysticks() > 0)
        {
            joystick_ = SDL_JoystickOpen(0);

            if (joystick_)
            {
                std::printf(
                    "Pulse: Controller connected: %s\n",
                    SDL_JoystickName(joystick_)
                );
            }
        }

        SDL_AddEventWatch(SDLEventWatcher, this);

        initialized_ = true;
        std::printf("Pulse: Navigation initialized.\n");

        return true;
    }

    void Navigation::Shutdown()
    {
        if (!initialized_)
            return;

        SDL_DelEventWatch(SDLEventWatcher, this);

        if (joystick_)
        {
            SDL_JoystickClose(joystick_);
            joystick_ = nullptr;
        }

        initialized_ = false;
    }

    int Navigation::SDLEventWatcher(
        void* userdata,
        SDL_Event* event
    )
    {
        Navigation* navigation =
            static_cast<Navigation*>(userdata);

        if (navigation)
            return navigation->HandleEvent(event);

        return 1;
    }

    int Navigation::HandleEvent(SDL_Event* event)
    {
        if (!event)
            return 1;

        switch (event->type)
        {
            case SDL_JOYHATMOTION:
                if (event->jhat.value & SDL_HAT_UP)
                    MoveSelection(-1);
                else if (event->jhat.value & SDL_HAT_DOWN)
                    MoveSelection(1);
                break;

            case SDL_JOYAXISMOTION:
                if (event->jaxis.axis == 1)
                {
                    const int value = event->jaxis.value;
                    const int threshold = 16000;

                    int direction = 0;

                    if (value < -threshold)
                        direction = -1;
                    else if (value > threshold)
                        direction = 1;

                    if (direction != 0 && lastAxisY_ == 0)
                        MoveSelection(direction);

                    lastAxisY_ = direction;
                }
                break;

            case SDL_JOYBUTTONDOWN:
                // Standard SDL PlayStation controller mapping:
                // 0 = Cross, 1 = Circle.
                if (event->jbutton.button == 0)
                    ActivateSelection();
                else if (event->jbutton.button == 1)
                    GoHome();
                break;

            case SDL_KEYDOWN:
                switch (event->key.keysym.sym)
                {
                    case SDLK_UP:
                        MoveSelection(-1);
                        break;

                    case SDLK_DOWN:
                        MoveSelection(1);
                        break;

                    case SDLK_RETURN:
                    case SDLK_SPACE:
                        ActivateSelection();
                        break;

                    case SDLK_ESCAPE:
                    case SDLK_BACKSPACE:
                        GoHome();
                        break;

                    default:
                        break;
                }
                break;

            default:
                break;
        }

        return 1;
    }

    void Navigation::MoveSelection(int direction)
    {
        selectedIndex_ += direction;

        if (selectedIndex_ < 0)
            selectedIndex_ = 2;

        if (selectedIndex_ > 2)
            selectedIndex_ = 0;
    }

    void Navigation::ActivateSelection()
    {
        activeScreen_ = static_cast<Screen>(selectedIndex_);
    }

    void Navigation::GoHome()
    {
        selectedIndex_ = 0;
        activeScreen_ = Screen::Home;
    }

    int Navigation::GetSelectedIndex() const
    {
        return selectedIndex_;
    }

    Screen Navigation::GetActiveScreen() const
    {
        return activeScreen_;
    }
}
