#include "ui/FontManager.h"

#include <cstdio>

#ifndef PULSE_DESKTOP
#include <orbis/Sysmodule.h>
#endif

namespace Pulse
{
    FontManager::FontManager()
        : library_(nullptr),
          displayFont_(nullptr),
          bodyFont_(nullptr),
          moduleLoaded_(false),
          initialized_(false)
    {
    }

    FontManager::~FontManager()
    {
        Shutdown();
    }

    bool FontManager::Initialize(
        const char* displayFontPath,
        const char* bodyFontPath
    )
    {
        if (initialized_)
            return true;

        if (!displayFontPath || !bodyFontPath)
        {
            std::printf("Pulse: Invalid font paths.\n");
            return false;
        }

#ifndef PULSE_DESKTOP
        // Load the PS4 FreeType system module.
        int result = sceSysmoduleLoadModule(
            ORBIS_SYSMODULE_FREETYPE_OL
        );

        if (result < 0)
        {
            std::printf(
                "Pulse: FreeType system module failed: %d\n",
                result
            );
            return false;
        }

        moduleLoaded_ = true;
#else
        moduleLoaded_ = false;
#endif

        // Initialize FreeType.
        FT_Error error = FT_Init_FreeType(&library_);

        if (error)
        {
            std::printf(
                "Pulse: FT_Init_FreeType failed: %d\n",
                error
            );

            Shutdown();
            return false;
        }

        // Load the display font.
        error = FT_New_Face(
            library_,
            displayFontPath,
            0,
            &displayFont_
        );

        if (error)
        {
            std::printf(
                "Pulse: Could not load display font: %s (%d)\n",
                displayFontPath,
                error
            );

            Shutdown();
            return false;
        }

        // Load the interface/body font.
        error = FT_New_Face(
            library_,
            bodyFontPath,
            0,
            &bodyFont_
        );

        if (error)
        {
            std::printf(
                "Pulse: Could not load body font: %s (%d)\n",
                bodyFontPath,
                error
            );

            Shutdown();
            return false;
        }

        initialized_ = true;

        std::printf("Pulse: FreeType initialized.\n");
        std::printf("Pulse: Display font loaded.\n");
        std::printf("Pulse: Body font loaded.\n");

        return true;
    }

    FT_Face FontManager::GetFont(FontRole role) const
    {
        if (!initialized_)
            return nullptr;

        switch (role)
        {
            case FontRole::Display:
                return displayFont_;

            case FontRole::Body:
                return bodyFont_;

            default:
                return nullptr;
        }
    }

    bool FontManager::IsInitialized() const
    {
        return initialized_;
    }

    void FontManager::Shutdown()
    {
        if (displayFont_)
        {
            FT_Done_Face(displayFont_);
            displayFont_ = nullptr;
        }

        if (bodyFont_)
        {
            FT_Done_Face(bodyFont_);
            bodyFont_ = nullptr;
        }

        if (library_)
        {
            FT_Done_FreeType(library_);
            library_ = nullptr;
        }

        initialized_ = false;

        // Keep the PS4 system module loaded for the application lifetime.
        // FreeType resources are released above.
        (void)moduleLoaded_;
    }
}
