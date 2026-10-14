
#include "ui.h"
#include "fonts.h"

#include <string.h>

static const Color CONTROL_INPUT = {
    51, 65, 85, 255
};

static const Color CONTROL_BORDER = {
    100, 116, 139, 255
};

static const Color CONTROL_TEXT = {
    241, 245, 249, 255
};

static const Color CONTROL_MUTED = {
    148, 163, 184, 255
};

static const Color CONTROL_FOCUS = {
    96, 165, 250, 255
};

void UI_ButtonInit(
    UIButton *button,
    const char *label,
    Color background,
    Color foreground
)
{
    *button = (UIButton){0};

    button->label = label;
    button->background = background;
    button->foreground = foreground;
}

bool UI_ButtonUpdate(
    UIButton *button,
    Rectangle bounds
)
{
    button->bounds = bounds;

    button->hovered = CheckCollisionPointRec(
        GetMousePosition(),
        bounds
    );

    button->clicked =
        button->hovered &&
        IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

    return button->clicked;
}

void UI_ButtonDraw(
    const UIButton *button
)
{
    Color background = button->background;

    if (button->hovered)
    {
        background = ColorBrightness(
            background,
            0.15f
        );
    }

    DrawRectangleRec(
        button->bounds,
        background
    );

    Font font = Fonts_Get()->semibold;

    const float fontSize = 18.0f;
    const float spacing = 0.5f;

    Vector2 textSize = MeasureTextEx(
        font,
        button->label,
        fontSize,
        spacing
    );

    Vector2 position = {
        button->bounds.x +
            (button->bounds.width - textSize.x) / 2.0f,

        button->bounds.y +
            (button->bounds.height - textSize.y) / 2.0f
    };

    DrawTextEx(
        font,
        button->label,
        position,
        fontSize,
        spacing,
        button->foreground
    );
}

void UI_TextInputInit(
    UITextInput *input
)
{
    *input = (UITextInput){0};
}

static void DeleteAt(
    UITextInput *input,
    int index
)
{
    if (index < 0 ||
        index >= input->length)
    {
        return;
    }

    memmove(
        &input->text[index],
        &input->text[index + 1],
        (size_t)(input->length - index)
    );

    input->length--;
}

void UI_TextInputUpdate(
    UITextInput *input,
    Rectangle bounds
)
{
    input->bounds = bounds;

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        input->focused =
            CheckCollisionPointRec(
                GetMousePosition(),
                bounds
            );
    }

    if (!input->focused)
    {
        return;
    }

    int key = GetCharPressed();

    while (key > 0)
    {
        if (key >= 32 &&
            key <= 126 &&
            input->length < UI_TEXT_CAPACITY - 1)
        {
            memmove(
                &input->text[input->cursor + 1],
                &input->text[input->cursor],
                (size_t)(
                    input->length -
                    input->cursor + 1
                )
            );

            input->text[input->cursor] = (char)key;

            input->cursor++;
            input->length++;
        }

        key = GetCharPressed();
    }

    if (IsKeyPressed(KEY_BACKSPACE) &&
        input->cursor > 0)
    {
        DeleteAt(
            input,
            input->cursor - 1
        );

        input->cursor--;
    }

    if (IsKeyPressed(KEY_DELETE) &&
        input->cursor < input->length)
    {
        DeleteAt(
            input,
            input->cursor
        );
    }

    if (IsKeyPressed(KEY_LEFT) &&
        input->cursor > 0)
    {
        input->cursor--;
    }

    if (IsKeyPressed(KEY_RIGHT) &&
        input->cursor < input->length)
    {
        input->cursor++;
    }

    if (IsKeyPressed(KEY_HOME))
    {
        input->cursor = 0;
    }

    if (IsKeyPressed(KEY_END))
    {
        input->cursor = input->length;
    }

    if (IsKeyPressed(KEY_ESCAPE))
    {
        input->focused = false;
    }

    // Measure using JetBrains Mono so the
    // horizontal scroll matches the text.
    const float fontSize = 18.0f;
    const float spacing = 0.5f;
    const int padding = 12;

    int availableWidth =
        (int)bounds.width - padding * 2;

    char beforeCursor[UI_TEXT_CAPACITY];

    memcpy(
        beforeCursor,
        input->text,
        (size_t)input->cursor
    );

    beforeCursor[input->cursor] = '\0';

    int cursorPixels = (int)MeasureTextEx(
        Fonts_Get()->mono,
        beforeCursor,
        fontSize,
        spacing
    ).x;

    if (cursorPixels - input->scrollX >
        availableWidth - 4)
    {
        input->scrollX =
            cursorPixels - availableWidth + 4;
    }

    if (cursorPixels < input->scrollX)
    {
        input->scrollX = cursorPixels;
    }

    if (input->scrollX < 0)
    {
        input->scrollX = 0;
    }
}

void UI_TextInputDraw(
    const UITextInput *input,
    const char *placeholder
)
{
    DrawRectangleRec(
        input->bounds,
        CONTROL_INPUT
    );

    DrawRectangleLinesEx(
        input->bounds,
        1.0f,
        input->focused
            ? CONTROL_FOCUS
            : CONTROL_BORDER
    );

    Font font = Fonts_Get()->mono;

    const float fontSize = 18.0f;
    const float spacing = 0.5f;

    int x = (int)input->bounds.x + 12;

    int y = (int)input->bounds.y +
        ((int)input->bounds.height - 18) / 2;

    BeginScissorMode(
        x,
        (int)input->bounds.y + 2,
        (int)input->bounds.width - 24,
        (int)input->bounds.height - 4
    );

    if (input->length == 0 &&
        !input->focused)
    {
        DrawTextEx(
            font,
            placeholder,
            (Vector2){
                (float)x,
                (float)y
            },
            fontSize,
            spacing,
            CONTROL_MUTED
        );
    }
    else
    {
        DrawTextEx(
            font,
            input->text,
            (Vector2){
                (float)(x - input->scrollX),
                (float)y
            },
            fontSize,
            spacing,
            CONTROL_TEXT
        );
    }

    if (input->focused)
    {
        char beforeCursor[UI_TEXT_CAPACITY];

        memcpy(
            beforeCursor,
            input->text,
            (size_t)input->cursor
        );

        beforeCursor[input->cursor] = '\0';

        int cursorX = x +
            (int)MeasureTextEx(
                font,
                beforeCursor,
                fontSize,
                spacing
            ).x -
            input->scrollX;

        if (((int)(GetTime() * 2.0)) % 2 == 0)
        {
            DrawRectangle(
                cursorX,
                y - 1,
                2,
                21,
                CONTROL_TEXT
            );
        }
    }

    EndScissorMode();
}
