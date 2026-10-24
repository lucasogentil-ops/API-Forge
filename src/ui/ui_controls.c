#include "ui.h"
#include "fonts.h"

#include <string.h>
#include <stdbool.h>
#include <math.h>

#define INPUT_FONT_SIZE 17.0f
#define INPUT_SPACING 0.5f
#define INPUT_PADDING 12.0f

static void InputNormalize(UITextInput *input)
{
    input->text[UI_TEXT_CAPACITY - 1] = '\0';
    input->length = (int)strlen(input->text);
    if (input->cursor < 0)
    {
        input->cursor = 0;
    }
    if (input->cursor > input->length)
    {
        input->cursor = input->length;
    }
    if (input->scrollX < 0)
    {
        input->scrollX = 0;
    }
}

void UI_ButtonInit(UIButton *button, const char *label, Color background, Color foreground)
{
    *button = (UIButton){0};
    button->label = label;
    button->background = background;
    button->foreground = foreground;
}

bool UI_ButtonUpdate(UIButton *button, Rectangle bounds)
{
    button->bounds = bounds;
    button->hovered = CheckCollisionPointRec(GetMousePosition(), bounds);
    button->clicked = button->hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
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
    const float fontSize = 17.0f;
    Vector2 size = MeasureTextEx(font, button->label, fontSize, 0.5f);
    Vector2 position = {button->bounds.x + (button->bounds.width - size.x) / 2.0f,
                        button->bounds.y + (button->bounds.height - size.y) / 2.0f};
    DrawTextEx(font, button->label, position, fontSize, 0.5f, button->foreground);
}

void UI_TextInputInit(UITextInput *input)
{
    *input = (UITextInput){0};
}

static float InputPrefixWidth(const UITextInput *input, int count)
{
    if (count < 0)
    {
        count = 0;
    }
    if (count > input->length)
    {
        count = input->length;
    }
    char prefix[UI_TEXT_CAPACITY];
    memcpy(prefix, input->text, (size_t)count);
    prefix[count] = '\0';
    return MeasureTextEx(Fonts_Get()->mono, prefix, INPUT_FONT_SIZE, INPUT_SPACING).x;
}

static void InputInsertCharacter(UITextInput *input, char character)
{
    InputNormalize(input);
    if (input->length >= UI_TEXT_CAPACITY - 1)
    {
        return;
    }
    memmove(input->text + input->cursor + 1, input->text + input->cursor,
            (size_t)(input->length - input->cursor + 1));
    input->text[input->cursor++] = character;
    input->length++;
}

static void InputDeleteCharacter(UITextInput *input, int position)
{
    InputNormalize(input);
    if (position < 0 || position >= input->length)
    {
        return;
    }
    memmove(input->text + position, input->text + position + 1, (size_t)(input->length - position));
    input->length--;
    if (input->cursor > position)
    {
        input->cursor--;
    }
    if (input->cursor > input->length)
    {
        input->cursor = input->length;
    }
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
    if (!clipboard)
    {
        return;
    }
    for (const unsigned char *p = (const unsigned char *)clipboard; *p != '\0'; p++)
    {
        if (*p == '\r' || *p == '\n')
        {
            break;
        }
        if (*p >= 32 && *p <= 126)
        {
            InputInsertCharacter(input, (char)*p);
        }
    }
}

static void InputEnsureCursorVisible(UITextInput *input)
{
    float cursorWidth = InputPrefixWidth(input, input->cursor);
    float available = input->bounds.width - 2.0f * INPUT_PADDING;
    if (available < 1.0f)
    {
        available = 1.0f;
    }
    if (cursorWidth - input->scrollX > available)
    {
        input->scrollX = (int)ceilf(cursorWidth - available);
    }
    if (cursorWidth - input->scrollX < 0.0f)
    {
        input->scrollX = (int)floorf(cursorWidth);
    }
    if (input->scrollX < 0)
    {
        input->scrollX = 0;
    }
}

void UI_TextInputUpdate(UITextInput *input, Rectangle bounds)
{
    input->bounds = bounds;
    InputNormalize(input);

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        bool inside = CheckCollisionPointRec(GetMousePosition(), bounds);
        input->focused = inside;
        if (inside)
        {
            float mouseX = GetMousePosition().x - bounds.x - INPUT_PADDING + input->scrollX;
            int bestCursor = 0;
            float bestDistance = fabsf(mouseX);
            for (int i = 1; i <= input->length; i++)
            {
                float distance = fabsf(mouseX - InputPrefixWidth(input, i));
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
    {
        return;
    }

    bool controlDown = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    if (controlDown && IsKeyPressed(KEY_A))
    {
        InputClear(input);
    }
    if (controlDown && IsKeyPressed(KEY_C))
    {
        SetClipboardText(input->text);
    }
    if (controlDown && IsKeyPressed(KEY_X))
    {
        SetClipboardText(input->text);
        InputClear(input);
    }
    if (controlDown && IsKeyPressed(KEY_V))
    {
        InputPaste(input);
    }

    if (!controlDown)
    {
        int character = GetCharPressed();
        while (character > 0)
        {
            if (character >= 32 && character <= 126)
            {
                InputInsertCharacter(input, (char)character);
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

    if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && input->cursor > 0)
    {
        InputDeleteCharacter(input, input->cursor - 1);
    }
    if ((IsKeyPressed(KEY_DELETE) || IsKeyPressedRepeat(KEY_DELETE)) &&
        input->cursor < input->length)
    {
        InputDeleteCharacter(input, input->cursor);
    }
    if ((IsKeyPressed(KEY_LEFT) || IsKeyPressedRepeat(KEY_LEFT)) && input->cursor > 0)
    {
        input->cursor--;
    }
    if ((IsKeyPressed(KEY_RIGHT) || IsKeyPressedRepeat(KEY_RIGHT)) && input->cursor < input->length)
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

    InputNormalize(input);
    InputEnsureCursorVisible(input);
}

void UI_TextInputDraw(const UITextInput *input, const char *placeholder)
{
    Color background = {51, 65, 85, 255};
    Color border = input->focused ? (Color){96, 165, 250, 255} : (Color){71, 85, 105, 255};
    Color textColor = {241, 245, 249, 255};
    Color muted = {148, 163, 184, 255};

    DrawRectangleRec(input->bounds, background);
    DrawRectangleLinesEx(input->bounds, 1.0f, border);

    float textX = input->bounds.x + INPUT_PADDING;
    float textY = input->bounds.y + (input->bounds.height - INPUT_FONT_SIZE) / 2.0f;

    BeginScissorMode((int)(input->bounds.x + 2), (int)(input->bounds.y + 2),
                     (int)(input->bounds.width - 4), (int)(input->bounds.height - 4));

    DrawTextEx(Fonts_Get()->mono, input->length == 0 ? placeholder : input->text,
               (Vector2){textX - (input->length == 0 ? 0 : input->scrollX), textY}, INPUT_FONT_SIZE,
               INPUT_SPACING, input->length == 0 ? muted : textColor);

    if (input->focused && ((int)(GetTime() * 2.0)) % 2 == 0)
    {
        float cursorX = textX - input->scrollX + InputPrefixWidth(input, input->cursor);
        DrawRectangle((int)cursorX, (int)textY, 2, (int)INPUT_FONT_SIZE + 3, textColor);
    }
    EndScissorMode();
}
