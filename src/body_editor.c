
#include "body_editor.h"
#include "fonts.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>

#define EDITOR_FONT_SIZE 17.0f
#define EDITOR_SPACING 0.5f
#define EDITOR_LINE_HEIGHT 24
#define EDITOR_PADDING 12

static int LineStart(const BodyEditor *editor, int position)
{
    while (position > 0 &&
           editor->text[position - 1] != '\n')
    {
        position--;
    }

    return position;
}

static int LineEnd(const BodyEditor *editor, int position)
{
    while (position < editor->length &&
           editor->text[position] != '\n')
    {
        position++;
    }

    return position;
}

static int LineNumber(const BodyEditor *editor, int position)
{
    int line = 0;

    for (int i = 0; i < position; i++)
    {
        if (editor->text[i] == '\n')
            line++;
    }

    return line;
}

static int PositionAtLine(
    const BodyEditor *editor,
    int targetLine,
    int column
)
{
    int position = 0;
    int line = 0;

    while (position < editor->length && line < targetLine)
    {
        if (editor->text[position] == '\n')
            line++;

        position++;
    }

    int end = LineEnd(editor, position);
    int available = end - position;

    if (column > available)
        column = available;

    return position + column;
}

static int TotalLines(const BodyEditor *editor)
{
    return LineNumber(editor, editor->length) + 1;
}

static int VisibleLines(const BodyEditor *editor)
{
    int lines =
        ((int)editor->bounds.height - EDITOR_PADDING * 2)
        / EDITOR_LINE_HEIGHT;

    return lines > 0 ? lines : 1;
}

static bool HasSelection(const BodyEditor *editor)
{
    return editor->cursor != editor->anchor;
}

static int SelectionStart(const BodyEditor *editor)
{
    return editor->cursor < editor->anchor
        ? editor->cursor : editor->anchor;
}

static int SelectionEnd(const BodyEditor *editor)
{
    return editor->cursor > editor->anchor
        ? editor->cursor : editor->anchor;
}

static void EnsureCursorVisible(BodyEditor *editor)
{
    int line = LineNumber(editor, editor->cursor);
    int visible = VisibleLines(editor);

    if (line < editor->scrollLine)
        editor->scrollLine = line;

    if (line >= editor->scrollLine + visible)
        editor->scrollLine = line - visible + 1;

    if (editor->scrollLine < 0)
        editor->scrollLine = 0;
}

static void DeleteSelection(BodyEditor *editor)
{
    if (!HasSelection(editor))
        return;

    int start = SelectionStart(editor);
    int end = SelectionEnd(editor);

    memmove(
        editor->text + start,
        editor->text + end,
        (size_t)(editor->length - end + 1)
    );

    editor->length -= end - start;
    editor->cursor = start;
    editor->anchor = start;
}

static void InsertCharacter(BodyEditor *editor, char character)
{
    DeleteSelection(editor);

    if (editor->length >= BODY_CAPACITY - 1)
        return;

    memmove(
        editor->text + editor->cursor + 1,
        editor->text + editor->cursor,
        (size_t)(editor->length - editor->cursor + 1)
    );

    editor->text[editor->cursor] = character;
    editor->cursor++;
    editor->length++;
    editor->anchor = editor->cursor;
}

static void InsertText(BodyEditor *editor, const char *text)
{
    if (text == NULL)
        return;

    DeleteSelection(editor);

    for (const char *p = text; *p != '\0'; p++)
    {
        if (*p == '\r')
        {
            if (p[1] == '\n')
                continue;

            InsertCharacter(editor, '\n');
        }
        else if (*p == '\n')
        {
            InsertCharacter(editor, '\n');
        }
        else if (*p == '\t')
        {
            InsertCharacter(editor, ' ');
            InsertCharacter(editor, ' ');
        }
        else if ((unsigned char)*p >= 32 &&
                 (unsigned char)*p <= 126)
        {
            InsertCharacter(editor, *p);
        }
    }
}

static void CopySelection(const BodyEditor *editor)
{
    if (!HasSelection(editor))
        return;

    int start = SelectionStart(editor);
    int end = SelectionEnd(editor);
    int count = end - start;

    char selection[BODY_CAPACITY];

    memcpy(
        selection,
        editor->text + start,
        (size_t)count
    );

    selection[count] = '\0';

    SetClipboardText(selection);
}

static void DeleteCharacter(BodyEditor *editor, int position)
{
    if (position < 0 || position >= editor->length)
        return;

    memmove(
        editor->text + position,
        editor->text + position + 1,
        (size_t)(editor->length - position)
    );

    editor->length--;
}

static void UpdatePreferredColumn(BodyEditor *editor)
{
    editor->preferredColumn =
        editor->cursor - LineStart(editor, editor->cursor);
}

static float MeasurePrefix(
    const BodyEditor *editor,
    int start,
    int end
)
{
    if (end < start)
        end = start;

    char prefix[BODY_CAPACITY];
    int count = end - start;

    memcpy(
        prefix,
        editor->text + start,
        (size_t)count
    );

    prefix[count] = '\0';

    return MeasureTextEx(
        Fonts_Get()->mono,
        prefix,
        EDITOR_FONT_SIZE,
        EDITOR_SPACING
    ).x;
}

void BodyEditor_Init(BodyEditor *editor)
{
    *editor = (BodyEditor){0};
}

void BodyEditor_Update(BodyEditor *editor, Rectangle bounds)
{
    editor->bounds = bounds;

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        bool inside = CheckCollisionPointRec(
            GetMousePosition(),
            bounds
        );

        editor->focused = inside;

        if (inside)
        {
            Vector2 mouse = GetMousePosition();

            int clickedLine =
                editor->scrollLine +
                ((int)(mouse.y - bounds.y) - EDITOR_PADDING)
                / EDITOR_LINE_HEIGHT;

            if (clickedLine < 0)
                clickedLine = 0;

            int total = TotalLines(editor);

            if (clickedLine >= total)
                clickedLine = total - 1;

            int start = PositionAtLine(
                editor,
                clickedLine,
                0
            );

            int end = LineEnd(editor, start);
            int bestPosition = start;

            float bestDistance = 1000000.0f;

            for (int p = start; p <= end; p++)
            {
                float pixelX = MeasurePrefix(
                    editor, start, p
                );

                float distance =
                    mouse.x -
                    (bounds.x + EDITOR_PADDING + pixelX);

                if (distance < 0)
                    distance = -distance;

                if (distance < bestDistance)
                {
                    bestDistance = distance;
                    bestPosition = p;
                }
            }

            editor->cursor = bestPosition;
            editor->anchor = bestPosition;
            UpdatePreferredColumn(editor);
        }
    }

    Vector2 mouse = GetMousePosition();

    if (CheckCollisionPointRec(mouse, bounds))
    {
        float wheel = GetMouseWheelMove();

        if (wheel != 0.0f)
        {
            editor->scrollLine -= (int)(wheel * 3.0f);

            int maximum =
                TotalLines(editor) - VisibleLines(editor);

            if (maximum < 0)
                maximum = 0;

            if (editor->scrollLine < 0)
                editor->scrollLine = 0;

            if (editor->scrollLine > maximum)
                editor->scrollLine = maximum;
        }
    }

    if (!editor->focused)
        return;

    bool controlDown =
        IsKeyDown(KEY_LEFT_CONTROL) ||
        IsKeyDown(KEY_RIGHT_CONTROL);

    bool shiftDown =
        IsKeyDown(KEY_LEFT_SHIFT) ||
        IsKeyDown(KEY_RIGHT_SHIFT);

    bool changedText = false;
    bool movedCursor = false;

    // Clipboard shortcuts
    if (controlDown && IsKeyPressed(KEY_A))
    {
        editor->anchor = 0;
        editor->cursor = editor->length;
        movedCursor = true;
    }

    if (controlDown && IsKeyPressed(KEY_C))
    {
        CopySelection(editor);
    }

    if (controlDown && IsKeyPressed(KEY_X))
    {
        if (HasSelection(editor))
        {
            CopySelection(editor);
            DeleteSelection(editor);
            changedText = true;
        }
    }

    if (controlDown && IsKeyPressed(KEY_V))
    {
        const char *clipboard = GetClipboardText();

        if (clipboard != NULL)
        {
            InsertText(editor, clipboard);
            changedText = true;
        }
    }

    // Normal typing (ignore characters while Ctrl is held)
    if (!controlDown)
    {
        int character = GetCharPressed();

        while (character > 0)
        {
            if (character >= 32 && character <= 126)
            {
                InsertCharacter(editor, (char)character);
                changedText = true;
            }

            character = GetCharPressed();
        }
    }
    else
    {
        // Drain any queued character events from shortcuts.
        while (GetCharPressed() > 0)
        {
        }
    }

    if (!controlDown &&
        ((IsKeyPressed(KEY_ENTER) || IsKeyPressedRepeat(KEY_ENTER)) ||
         (IsKeyPressed(KEY_KP_ENTER) || IsKeyPressedRepeat(KEY_KP_ENTER))))
    {
        InsertCharacter(editor, '\n');
        changedText = true;
    }

    if (!controlDown && (IsKeyPressed(KEY_TAB) || IsKeyPressedRepeat(KEY_TAB)))
    {
        InsertCharacter(editor, ' ');
        InsertCharacter(editor, ' ');
        changedText = true;
    }

    // Backspace: initial press and operating-system-style held-key repeat.
    if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)))
    {
        if (HasSelection(editor))
        {
            DeleteSelection(editor);
            changedText = true;
        }
        else if (editor->cursor > 0)
        {
            DeleteCharacter(editor, editor->cursor - 1);
            editor->cursor--;
            editor->anchor = editor->cursor;
            changedText = true;
        }
    }

    // Delete: initial press and held-key repeat.
    if ((IsKeyPressed(KEY_DELETE) || IsKeyPressedRepeat(KEY_DELETE)))
    {
        if (HasSelection(editor))
        {
            DeleteSelection(editor);
            changedText = true;
        }
        else if (editor->cursor < editor->length)
        {
            DeleteCharacter(editor, editor->cursor);
            editor->anchor = editor->cursor;
            changedText = true;
        }
    }

    // Horizontal cursor movement with held-key repeat.
    if ((IsKeyPressed(KEY_LEFT) || IsKeyPressedRepeat(KEY_LEFT)))
    {
        if (editor->cursor > 0)
            editor->cursor--;

        movedCursor = true;
    }

    if ((IsKeyPressed(KEY_RIGHT) || IsKeyPressedRepeat(KEY_RIGHT)))
    {
        if (editor->cursor < editor->length)
            editor->cursor++;

        movedCursor = true;
    }

    if ((IsKeyPressed(KEY_HOME) || IsKeyPressedRepeat(KEY_HOME)))
    {
        editor->cursor = LineStart(
            editor,
            editor->cursor
        );

        movedCursor = true;
    }

    if ((IsKeyPressed(KEY_END) || IsKeyPressedRepeat(KEY_END)))
    {
        editor->cursor = LineEnd(
            editor,
            editor->cursor
        );

        movedCursor = true;
    }

    if (movedCursor && !shiftDown &&
        !(controlDown && IsKeyDown(KEY_A)))
    {
        editor->anchor = editor->cursor;
    }

    if (changedText || movedCursor)
    {
        UpdatePreferredColumn(editor);
    }

    // Vertical cursor movement
    if ((IsKeyPressed(KEY_UP) || IsKeyPressedRepeat(KEY_UP)))
    {
        int line = LineNumber(
            editor,
            editor->cursor
        );

        if (line > 0)
        {
            editor->cursor = PositionAtLine(
                editor,
                line - 1,
                editor->preferredColumn
            );
        }

        if (!shiftDown)
            editor->anchor = editor->cursor;
    }

    if ((IsKeyPressed(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN)))
    {
        int line = LineNumber(
            editor,
            editor->cursor
        );

        if (line < TotalLines(editor) - 1)
        {
            editor->cursor = PositionAtLine(
                editor,
                line + 1,
                editor->preferredColumn
            );
        }

        if (!shiftDown)
            editor->anchor = editor->cursor;
    }

    if (IsKeyPressed(KEY_ESCAPE))
    {
        editor->focused = false;
    }

    EnsureCursorVisible(editor);
}

void BodyEditor_Draw(const BodyEditor *editor)
{
    Color background = {30, 41, 59, 255};

    Color border = editor->focused
        ? (Color){96, 165, 250, 255}
        : (Color){71, 85, 105, 255};

    Color textColor = {226, 232, 240, 255};
    Color muted = {148, 163, 184, 255};

    DrawRectangleRec(
        editor->bounds,
        background
    );

    DrawRectangleLinesEx(
        editor->bounds,
        1.0f,
        border
    );

    int x =
        (int)editor->bounds.x + EDITOR_PADDING;

    int y =
        (int)editor->bounds.y + EDITOR_PADDING;

    int visible = VisibleLines(editor);

    BeginScissorMode(
        (int)editor->bounds.x + 2,
        (int)editor->bounds.y + 2,
        (int)editor->bounds.width - 4,
        (int)editor->bounds.height - 4
    );

    if (editor->length == 0 && !editor->focused)
    {
        DrawTextEx(
            Fonts_Get()->mono,
            "Enter JSON request body...",
            (Vector2){(float)x, (float)y},
            EDITOR_FONT_SIZE,
            EDITOR_SPACING,
            muted
        );
    }
    else
    {
        int start = PositionAtLine(
            editor,
            editor->scrollLine,
            0
        );

        for (int line = 0; line < visible; line++)
        {
            if (start > editor->length)
                break;

            int end = LineEnd(editor, start);
            int count = end - start;

            char lineText[BODY_CAPACITY];

            memcpy(
                lineText,
                editor->text + start,
                (size_t)count
            );

            lineText[count] = '\0';

            // Draw selection highlight
            if (HasSelection(editor))
            {
                int selectionStart =
                    SelectionStart(editor);

                int selectionEnd =
                    SelectionEnd(editor);

                int highlightStart =
                    selectionStart > start
                        ? selectionStart : start;

                int highlightEnd =
                    selectionEnd < end
                        ? selectionEnd : end;

                if (highlightStart < highlightEnd)
                {
                    float beforeWidth = MeasurePrefix(
                        editor,
                        start,
                        highlightStart
                    );

                    float selectedWidth = MeasurePrefix(
                        editor,
                        highlightStart,
                        highlightEnd
                    );

                    DrawRectangle(
                        (int)(x + beforeWidth),
                        y + line * EDITOR_LINE_HEIGHT,
                        (int)selectedWidth + 2,
                        EDITOR_LINE_HEIGHT,
                        (Color){37, 99, 235, 140}
                    );
                }
            }

            DrawTextEx(
                Fonts_Get()->mono,
                lineText,
                (Vector2){
                    (float)x,
                    (float)(y + line * EDITOR_LINE_HEIGHT)
                },
                EDITOR_FONT_SIZE,
                EDITOR_SPACING,
                textColor
            );

            if (end == editor->length)
                break;

            start = end + 1;
        }
    }

    // Draw blinking cursor
    if (editor->focused &&
        ((int)(GetTime() * 2.0)) % 2 == 0)
    {
        int line = LineNumber(
            editor,
            editor->cursor
        );

        int start = LineStart(
            editor,
            editor->cursor
        );

        float cursorX = x + MeasurePrefix(
            editor,
            start,
            editor->cursor
        );

        float cursorY =
            (float)(
                y +
                (line - editor->scrollLine)
                * EDITOR_LINE_HEIGHT
            );

        DrawRectangle(
            (int)cursorX,
            (int)cursorY,
            2,
            (int)EDITOR_FONT_SIZE + 3,
            textColor
        );
    }

    EndScissorMode();
}

bool BodyEditor_CheckJSON(
    const char *text,
    char *message,
    int messageSize
)
{
    if (message == NULL || messageSize <= 0)
        return false;

    if (text == NULL)
        text = "";

    while (isspace((unsigned char)*text))
        text++;

    if (*text == '\0')
    {
        snprintf(
            message,
            (size_t)messageSize,
            "POST request body is empty."
        );

        return false;
    }

    // Basic structural check, not a full JSON parser.
    if (*text != '{' && *text != '[')
    {
        snprintf(
            message,
            (size_t)messageSize,
            "JSON must begin with { or [."
        );

        return false;
    }

    char stack[BODY_CAPACITY];
    int depth = 0;

    bool inString = false;
    bool escaped = false;

    for (const char *p = text; *p != '\0'; p++)
    {
        char c = *p;

        if (inString)
        {
            if (escaped)
            {
                escaped = false;
            }
            else if (c == '\\')
            {
                escaped = true;
            }
            else if (c == '"')
            {
                inString = false;
            }

            continue;
        }

        if (c == '"')
        {
            inString = true;
        }
        else if (c == '{' || c == '[')
        {
            if (depth >= BODY_CAPACITY)
            {
                snprintf(
                    message,
                    (size_t)messageSize,
                    "JSON nesting is too deep."
                );

                return false;
            }

            stack[depth++] = c;
        }
        else if (c == '}' || c == ']')
        {
            if (depth == 0 ||
                (c == '}' &&
                 stack[depth - 1] != '{') ||
                (c == ']' &&
                 stack[depth - 1] != '['))
            {
                snprintf(
                    message,
                    (size_t)messageSize,
                    "JSON brackets do not match."
                );

                return false;
            }

            depth--;
        }
    }

    if (inString)
    {
        snprintf(
            message,
            (size_t)messageSize,
            "JSON contains an unfinished string."
        );

        return false;
    }

    if (depth != 0)
    {
        snprintf(
            message,
            (size_t)messageSize,
            "JSON contains unclosed brackets."
        );

        return false;
    }

    size_t length = strlen(text);

    while (length > 0 &&
           isspace((unsigned char)text[length - 1]))
    {
        length--;
    }

    if (length == 0 ||
        (text[length - 1] != '}' &&
         text[length - 1] != ']'))
    {
        snprintf(
            message,
            (size_t)messageSize,
            "JSON must end with } or ]."
        );

        return false;
    }

    snprintf(
        message,
        (size_t)messageSize,
        "JSON structure check passed."
    );

    return true;
}
