
#ifndef BODY_EDITOR_H
#define BODY_EDITOR_H

#include "raylib.h"
#include <stdbool.h>

#define BODY_CAPACITY 8192

typedef struct
{
    Rectangle bounds;
    char text[BODY_CAPACITY];
    int length;
    int cursor;
    int anchor;
    int scrollLine;
    int preferredColumn;
    bool focused;
    const char *placeholder;
} BodyEditor;

void BodyEditor_Init(BodyEditor *editor);
void BodyEditor_Update(BodyEditor *editor, Rectangle bounds);
void BodyEditor_Draw(const BodyEditor *editor);

bool BodyEditor_CheckJSON(const char *text, char *message, int messageSize);

#endif
