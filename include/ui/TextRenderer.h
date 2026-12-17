#pragma once

#include "ui/FontManager.h"

#include <SDL2/SDL.h>
#include <freetype/freetype.h>

#include <string>
#include <vector>

namespace Pulse
{
    class TextRenderer
    {
    public:
        TextRenderer();
        ~TextRenderer();

        TextRenderer(const TextRenderer&) = delete;
        TextRenderer& operator=(const TextRenderer&) = delete;

        bool Initialize(SDL_Renderer* renderer, FontManager* fonts);
        void Shutdown();

        void DrawText(
            const char* text,
            int x,
            int y,
            FontRole role,
            int size,
            SDL_Color color
        );

        bool IsInitialized() const;

    private:
        struct Glyph
        {
            FontRole role;
            int size;
            unsigned long codepoint;

            SDL_Texture* texture;

            int width;
            int height;
            int bearingX;
            int bearingY;
            int advance;
        };

        Glyph* GetGlyph(
            FontRole role,
            int size,
            unsigned long codepoint
        );

        bool CreateGlyph(
            FT_Face face,
            FontRole role,
            int size,
            unsigned long codepoint,
            Glyph& output
        );

        SDL_Renderer* renderer_;
        FontManager* fonts_;

        std::vector<Glyph> glyphs_;
        bool initialized_;
    };
}
