
#include "fonts.h"

#include <stdio.h>

static AppFonts fonts = {0};

bool Fonts_Load(void)
{
    fonts.regular = LoadFontEx(
        "assets/fonts/Inter-Regular.ttf",
        32, NULL, 0
    );

    fonts.semibold = LoadFontEx(
        "assets/fonts/Inter-SemiBold.ttf",
        32, NULL, 0
    );

    fonts.mono = LoadFontEx(
        "assets/fonts/JetBrainsMono-Regular.ttf",
        32, NULL, 0
    );

    if (!IsFontValid(fonts.regular) ||
        !IsFontValid(fonts.semibold) ||
        !IsFontValid(fonts.mono))
    {
        fprintf(stderr, "Failed to load fonts.\n");
        Fonts_Unload();
        return false;
    }

    SetTextureFilter(
        fonts.regular.texture,
        TEXTURE_FILTER_BILINEAR
    );

    SetTextureFilter(
        fonts.semibold.texture,
        TEXTURE_FILTER_BILINEAR
    );

    SetTextureFilter(
        fonts.mono.texture,
        TEXTURE_FILTER_BILINEAR
    );

    fonts.loaded = true;

    printf("API Forge fonts loaded successfully.\n");

    return true;
}

void Fonts_Unload(void)
{
    if (IsFontValid(fonts.regular))
        UnloadFont(fonts.regular);

    if (IsFontValid(fonts.semibold))
        UnloadFont(fonts.semibold);

    if (IsFontValid(fonts.mono))
        UnloadFont(fonts.mono);

    fonts = (AppFonts){0};
}

const AppFonts *Fonts_Get(void)
{
    return &fonts;
}

void Fonts_DrawText(
    Font font,
    const char *text,
    Vector2 position,
    float size,
    Color color
)
{
    DrawTextEx(font, text, position, size, 0.5f, color);
}
