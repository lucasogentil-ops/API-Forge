
#ifndef UI_H
#define UI_H

#include "raylib.h"
#include <stdbool.h>

#define UI_TEXT_CAPACITY 2048

typedef struct
{
    Color background;
    Color surface;
    Color input;
    Color accent;
    Color text;
    Color muted;
    Color border;
    Color success;
} UITheme;

typedef struct
{
    Rectangle bounds;
    const char *label;
    Color background;
    Color foreground;
    bool hovered;
    bool clicked;
} UIButton;

typedef struct
{
    Rectangle bounds;
    char text[UI_TEXT_CAPACITY];
    int length;
    int cursor;
    int scrollX;
    bool focused;
} UITextInput;

void UI_ButtonInit(
    UIButton *button,
    const char *label,
    Color background,
    Color foreground
);

bool UI_ButtonUpdate(
    UIButton *button,
    Rectangle bounds
);

void UI_ButtonDraw(const UIButton *button);

void UI_TextInputInit(UITextInput *input);

void UI_TextInputUpdate(
    UITextInput *input,
    Rectangle bounds
);

void UI_TextInputDraw(
    const UITextInput *input,
    const char *placeholder
);

void UI_DrawWorkspace(int width, int height);

/*
 * Finish outstanding HTTP requests and
 * release UI-owned networking resources.
 *
 * Call before HttpClient_Shutdown().
 */
void UI_Shutdown(void);

#endif
