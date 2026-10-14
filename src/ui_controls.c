
#include "ui.h"
#include "fonts.h"

#include <string.h>
#include <stdbool.h>

#define INPUT_FONT_SIZE 17.0f
#define INPUT_SPACING 0.5f
#define INPUT_PADDING 12.0f

static bool InputHasSelection(const UITextInput *input)
{
    // Selection state is kept separately because UITextInput
    // currently has no anchor field.
    return false;
}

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

bool UI_ButtonUpdate(UIButton *button, Rectangle bounds)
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

void UI_ButtonDraw(const UIButton *button)
{
    Color background = button->background;

    if (button->hovered)
    {
        background = ColorBrightness(background, 0.15f);
    }

    DrawRectangleRec(button->bounds, background);

    Font font = Fonts_Get()->semibold;
    float fontSize = 17.0f;

    Vector2 size = MeasureTextEx(
        font,
        button->label,
        fontSize,
        0.5f
    );

    Vector2 position = {
        button->bounds.x +
            (button->bounds.width - size.x) / 2.0f,
        button->bounds.y +
            (button->bounds.height - size.y) / 2.0f
    };

    DrawTextEx(
        font,
        button->label,
        position,
        fontSize,
        0.5f,
        button->foreground
    );
}

void UI_TextInputInit(UITextInput *input)
{
    *input = (UITextInput){0};
}

static void InputInsertCharacter(
    UITextInput *input,
    char character
)
{
    if (input->length >= UI_TEXT_CAPACITY - 1)
        return;

    memmove(
        input->text + input->cursor + 1,
        input->text + input->cursor,
        (size_t)(input->length - input->cursor + 1)
    );

    input->text[input->cursor] = character;
    input->cursor++;
    input->length++;
}

static void InputDeleteCharacter(
    UITextInput *input,
    int position
)
{
    if (position < 0 || position >= input->length)
        return;

    memmove(
        input->text + position,
        input->text + position + 1,
        (size_t)(input->length - position)
    );

    input->length--;

    if (input->cursor > input->length)
        input->cursor = input->length;
}

static void InputClear(UITextInput *input)
{
    input->text[0] = '\0';
    input->length = 0;
    input->cursor = 0;
    input->scrollX = 0;
}

static void InputPaste(UITextInput *input)
{
    const char *clipboard = GetClipboardText();

    if (clipboard == NULL)
        return;

    for (const char *p = clipboard; *p != '\0'; p++)
    {
        if (*p == '\r' || *p == '\n')
            break;

        if ((unsigned char)*p < 32 ||
            (unsigned char)*p > 126)
            continue;

        InputInsertCharacter(input, *p);
    }
}

static float InputTextWidth(
    const char *text
)
{
    return MeasureTextEx(
        Fonts_Get()->mono,
        text,
        INPUT_FONT_SIZE,
        INPUT_SPACING
    ).x;
}

static float InputCursorWidth(
    const UITextInput *input
)
{
    char prefix[UI_TEXT_CAPACITY];

    memcpy(
        prefix,
        input->text,
        (size_t)input->cursor
    );

    prefix[input->cursor] = '\0';

    return InputTextWidth(prefix);
}

static void InputEnsureCursorVisible(UITextInput *input)
{
    float cursorWidth = InputCursorWidth(input);

    float availableWidth =
        input->bounds.width - INPUT_PADDING * 2.0f;

    if (cursorWidth - input->scrollX > availableWidth)
    {
        input->scrollX =
            (int)(cursorWidth - availableWidth);
    }

    if (cursorWidth - input->scrollX < 0)
    {
        input->scrollX = (int)cursorWidth;
    }

    if (input->scrollX < 0)
        input->scrollX = 0;
}

void UI_TextInputUpdate(UITextInput *input, Rectangle bounds)
{
    input->bounds = bounds;

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        bool inside = CheckCollisionPointRec(
            GetMousePosition(),
            bounds
        );

        input->focused = inside;

        if (inside)
        {
            float mouseX =
                GetMousePosition().x -
                bounds.x -
                INPUT_PADDING +
                input->scrollX;

            int bestCursor = 0;
            float bestDistance = 1000000.0f;

            for (int i = 0; i <= input->length; i++)
            {
                char prefix[UI_TEXT_CAPACITY];

                memcpy(
                    prefix,
                    input->text,
                    (size_t)i
                );

                prefix[i] = '\0';

                float width = InputTextWidth(prefix);
                float distance = mouseX - width;

                if (distance < 0)
                    distance = -distance;

                if (distance < bestDistance)
                {
                    bestDistance = distance;
                    bestCursor = i;
                }
            }

            input->cursor = bestCursor;
        }
    }

    if (!input->focused)
        return;

    bool controlDown =
        IsKeyDown(KEY_LEFT_CONTROL) ||
        IsKeyDown(KEY_RIGHT_CONTROL);

    // Ctrl+A: clear existing URL, ready to paste.
    // This is a replacement shortcut, not visual selection.
    if (controlDown && IsKeyPressed(KEY_A))
    {
        InputClear(input);
    }

    // Ctrl+C: copy entire URL.
    if (controlDown && IsKeyPressed(KEY_C))
    {
        SetClipboardText(input->text);
    }

    // Ctrl+X: cut entire URL.
    if (controlDown && IsKeyPressed(KEY_X))
    {
        SetClipboardText(input->text);
        InputClear(input);
    }

    // Ctrl+V: paste clipboard into URL.
    if (controlDown && IsKeyPressed(KEY_V))
    {
        InputPaste(input);
    }

    // Regular typing.
    if (!controlDown)
    {
        int character = GetCharPressed();

        while (character > 0)
        {
            if (character >= 32 && character <= 126)
            {
                InputInsertCharacter(
                    input,
                    (char)character
                );
            }

            character = GetCharPressed();
        }
    }
    else
    {
        while (GetCharPressed() > 0)
        {
        }
    }

    if (IsKeyPressed(KEY_BACKSPACE) &&
        input->cursor > 0)
    {
        InputDeleteCharacter(
            input,
            input->cursor - 1
        );

        input->cursor--;
    }

    if (IsKeyPressed(KEY_DELETE) &&
        input->cursor < input->length)
    {
        InputDeleteCharacter(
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

    InputEnsureCursorVisible(input);
}

void UI_TextInputDraw(
    const UITextInput *input,
    const char *placeholder
)
{
    Color background = {51, 65, 85, 255};

    Color border = input->focused
        ? (Color){96, 165, 250, 255}
        : (Color){71, 85, 105, 255};

    Color textColor = {241, 245, 249, 255};
    Color muted = {148, 163, 184, 255};

    DrawRectangleRec(
        input->bounds,
        background
    );

    DrawRectangleLinesEx(
        input->bounds,
        1.0f,
        border
    );

    float textX =
        input->bounds.x + INPUT_PADDING;

    float textY =
        input->bounds.y +
        (input->bounds.height - INPUT_FONT_SIZE) / 2.0f;

    BeginScissorMode(
        (int)(input->bounds.x + 2),
        (int)(input->bounds.y + 2),
        (int)(input->bounds.width - 4),
        (int)(input->bounds.height - 4)
    );

    if (input->length == 0)
    {
        DrawTextEx(
            Fonts_Get()->mono,
            placeholder,
            (Vector2){textX, textY},
            INPUT_FONT_SIZE,
            INPUT_SPACING,
            muted
        );
    }
    else
    {
        DrawTextEx(
            Fonts_Get()->mono,
            input->text,
            (Vector2){
                textX - input->scrollX,
                textY
            },
            INPUT_FONT_SIZE,
            INPUT_SPACING,
            textColor
        );
    }

    if (input->focused &&
        ((int)(GetTime() * 2.0)) % 2 == 0)
    {
        float cursorX =
            textX -
            input->scrollX +
            InputCursorWidth(input);

        DrawRectangle(
            (int)cursorX,
            (int)textY,
            2,
            (int)INPUT_FONT_SIZE + 3,
            textColor
        );
    }

    EndScissorMode();
}
