#pragma once

#ifdef PULSE_DESKTOP
#include <ft2build.h>
#include FT_FREETYPE_H
#else
#include <proto-include.h>
#endif

namespace Pulse
{
    enum class FontRole
    {
        Display,
        Body
    };

    class FontManager
    {
    public:
        FontManager();
        ~FontManager();

        FontManager(const FontManager&) = delete;
        FontManager& operator=(const FontManager&) = delete;

        bool Initialize(
            const char* displayFontPath,
            const char* bodyFontPath
        );

        void Shutdown();

        FT_Face GetFont(FontRole role) const;

        bool IsInitialized() const;

    private:
        FT_Library library_;
        FT_Face displayFont_;
        FT_Face bodyFont_;

        bool moduleLoaded_;
        bool initialized_;
    };
}
