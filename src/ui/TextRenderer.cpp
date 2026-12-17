#include "ui/TextRenderer.h"

#include <cstdio>
#include <cstring>

namespace Pulse
{
    TextRenderer::TextRenderer()
        : renderer_(nullptr),
          fonts_(nullptr),
          initialized_(false)
    {
    }

    TextRenderer::~TextRenderer()
    {
        Shutdown();
    }

    bool TextRenderer::Initialize(
        SDL_Renderer* renderer,
        FontManager* fonts
    )
    {
        if (!renderer || !fonts || !fonts->IsInitialized())
        {
            std::printf("Pulse: Invalid TextRenderer initialization.\n");
            return false;
        }

        renderer_ = renderer;
        fonts_ = fonts;
        initialized_ = true;

        std::printf("Pulse: TextRenderer initialized.\n");
        return true;
    }

    bool TextRenderer::IsInitialized() const
    {
        return initialized_;
    }

    void TextRenderer::Shutdown()
    {
        for (Glyph& glyph : glyphs_)
        {
            if (glyph.texture)
            {
                SDL_DestroyTexture(glyph.texture);
                glyph.texture = nullptr;
            }
        }

        glyphs_.clear();

        renderer_ = nullptr;
        fonts_ = nullptr;
        initialized_ = false;
    }

    TextRenderer::Glyph* TextRenderer::GetGlyph(
        FontRole role,
        int size,
        unsigned long codepoint
    )
    {
        for (Glyph& glyph : glyphs_)
        {
            if (glyph.role == role &&
                glyph.size == size &&
                glyph.codepoint == codepoint)
            {
                return &glyph;
            }
        }

        FT_Face face = fonts_->GetFont(role);

        if (!face)
            return nullptr;

        Glyph glyph{};

        if (!CreateGlyph(face, role, size, codepoint, glyph))
            return nullptr;

        glyphs_.push_back(glyph);
        return &glyphs_.back();
    }

    bool TextRenderer::CreateGlyph(
        FT_Face face,
        FontRole role,
        int size,
        unsigned long codepoint,
        Glyph& output
    )
    {
        output = {};
        output.role = role;
        output.size = size;
        output.codepoint = codepoint;

        if (FT_Set_Char_Size(
                face,
                0,
                static_cast<FT_F26Dot6>(size * 64),
                72,
                72) != 0)
        {
            return false;
        }

        // FT_LOAD_RENDER is bit 2 in the FreeType load flags.
        if (FT_Load_Char(face, codepoint, 4) != 0)
            return false;

        FT_GlyphSlot slot = face->glyph;

        if (!slot)
            return false;

        const FT_Bitmap& bitmap = slot->bitmap;

        output.width = static_cast<int>(bitmap.width);
        output.height = static_cast<int>(bitmap.rows);
        output.bearingX = slot->bitmap_left;
        output.bearingY = slot->bitmap_top;
        output.advance = static_cast<int>(slot->advance.x >> 6);

        if (output.width <= 0 || output.height <= 0)
            return true;

        SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(
            0,
            output.width,
            output.height,
            32,
            SDL_PIXELFORMAT_RGBA32
        );

        if (!surface)
        {
            std::printf(
                "Pulse: Glyph surface creation failed: %s\n",
                SDL_GetError()
            );
            return false;
        }

        if (SDL_LockSurface(surface) != 0)
        {
            SDL_FreeSurface(surface);
            return false;
        }

        for (int y = 0; y < output.height; ++y)
        {
            const int pitch = bitmap.pitch;
            const unsigned char* sourceRow;

            if (pitch >= 0)
                sourceRow = bitmap.buffer + (y * pitch);
            else
                sourceRow = bitmap.buffer +
                    ((output.height - 1 - y) * (-pitch));

            Uint32* destinationRow = reinterpret_cast<Uint32*>(
                static_cast<unsigned char*>(surface->pixels) +
                (y * surface->pitch)
            );

            for (int x = 0; x < output.width; ++x)
            {
                Uint8 alpha = 0;

                if (bitmap.pixel_mode == 1)
                {
                    const unsigned char byte = sourceRow[x / 8];
                    alpha = (byte & (0x80 >> (x % 8))) ? 255 : 0;
                }
                else
                {
                    alpha = sourceRow[x];
                }

                destinationRow[x] = SDL_MapRGBA(
                    surface->format,
                    255,
                    255,
                    255,
                    alpha
                );
            }
        }

        SDL_UnlockSurface(surface);

        output.texture = SDL_CreateTextureFromSurface(
            renderer_,
            surface
        );

        SDL_FreeSurface(surface);

        if (!output.texture)
        {
            std::printf(
                "Pulse: Glyph texture creation failed: %s\n",
                SDL_GetError()
            );
            return false;
        }

        SDL_SetTextureBlendMode(
            output.texture,
            SDL_BLENDMODE_BLEND
        );

        return true;
    }

    void TextRenderer::DrawText(
        const char* text,
        int x,
        int y,
        FontRole role,
        int size,
        SDL_Color color
    )
    {
        if (!initialized_ || !text || size <= 0)
            return;

        FT_Face face = fonts_->GetFont(role);

        if (!face)
            return;

        if (FT_Set_Char_Size(
                face,
                0,
                static_cast<FT_F26Dot6>(size * 64),
                72,
                72) != 0)
        {
            return;
        }

        const int baseline =
            y + static_cast<int>(face->size->metrics.ascender >> 6);

        int cursorX = x;
        FT_UInt previousGlyph = 0;

        const unsigned char* current =
            reinterpret_cast<const unsigned char*>(text);

        while (*current)
        {
            unsigned long codepoint = 0;

            if (*current < 0x80)
            {
                codepoint = *current++;
            }
            else if ((*current & 0xE0) == 0xC0)
            {
                codepoint = (*current++ & 0x1F) << 6;
                codepoint |= (*current++ & 0x3F);
            }
            else if ((*current & 0xF0) == 0xE0)
            {
                codepoint = (*current++ & 0x0F) << 12;
                codepoint |= (*current++ & 0x3F) << 6;
                codepoint |= (*current++ & 0x3F);
            }
            else if ((*current & 0xF8) == 0xF0)
            {
                codepoint = (*current++ & 0x07) << 18;
                codepoint |= (*current++ & 0x3F) << 12;
                codepoint |= (*current++ & 0x3F) << 6;
                codepoint |= (*current++ & 0x3F);
            }
            else
            {
                ++current;
                continue;
            }

            const FT_UInt glyphIndex =
                FT_Get_Char_Index(face, codepoint);

            if (previousGlyph && glyphIndex)
            {
                FT_Vector kerning{};

                if (FT_Get_Kerning(
                        face,
                        previousGlyph,
                        glyphIndex,
                        0,
                        &kerning) == 0)
                {
                    cursorX += static_cast<int>(kerning.x >> 6);
                }
            }

            Glyph* glyph = GetGlyph(role, size, codepoint);

            if (glyph)
            {
                if (glyph->texture)
                {
                    SDL_SetTextureColorMod(
                        glyph->texture,
                        color.r,
                        color.g,
                        color.b
                    );

                    SDL_SetTextureAlphaMod(
                        glyph->texture,
                        color.a
                    );

                    SDL_Rect destination = {
                        cursorX + glyph->bearingX,
                        baseline - glyph->bearingY,
                        glyph->width,
                        glyph->height
                    };

                    SDL_RenderCopy(
                        renderer_,
                        glyph->texture,
                        nullptr,
                        &destination
                    );
                }

                cursorX += glyph->advance;
            }

            previousGlyph = glyphIndex;
        }
    }
}
