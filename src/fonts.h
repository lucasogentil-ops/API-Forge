
#ifndef FONTS_H
#define FONTS_H

#include "raylib.h"
#include <stdbool.h>

typedef struct
{
    Font regular;
    Font semibold;
    Font mono;
    bool loaded;
} AppFonts;

bool Fonts_Load(void);
void Fonts_Unload(void);

const AppFonts *Fonts_Get(void);

void Fonts_DrawText(
    Font font,
    const char *text,
    Vector2 position,
    float size,
    Color color
);

#endif
