
#ifndef APP_H
#define APP_H

#include "raylib.h"

#define APP_WIDTH 1200
#define APP_HEIGHT 750

#define APP_MIN_WIDTH 900
#define APP_MIN_HEIGHT 600

#define APP_TITLE "API Forge"

typedef struct
{
    int screenWidth;
    int screenHeight;
    float elapsedTime;
    Color backgroundColor;
} AppState;

void App_Init(AppState *app);
void App_Update(AppState *app);
void App_Draw(const AppState *app);
void App_Shutdown(void);

#endif
