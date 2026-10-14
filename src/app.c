
#include "app.h"
#include "ui.h"
#include <stdio.h>
#include "fonts.h"

void App_Init(AppState *app)
{
    app->screenWidth = APP_WIDTH;
    app->screenHeight = APP_HEIGHT;
    app->elapsedTime = 0.0f;

    app->backgroundColor = (Color){
        15, 23, 42, 255
    };

    // Configure the window before initialization.
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);

    InitWindow(
        APP_WIDTH,
        APP_HEIGHT,
        APP_TITLE
    );

    if (!Fonts_Load())
    {
        TraceLog(LOG_WARNING, "Custom fonts unavailable.");
    }

    SetWindowMinSize(
        APP_MIN_WIDTH,
        APP_MIN_HEIGHT
    );

    SetTargetFPS(60);

    printf("API Forge initialized successfully.\n");
}

void App_Update(AppState *app)
{
    // Update current window dimensions.
    app->screenWidth = GetScreenWidth();
    app->screenHeight = GetScreenHeight();

    // Track time since the application started.
    app->elapsedTime += GetFrameTime();
}


void App_Draw(const AppState *app)
{
    BeginDrawing();

    UI_DrawWorkspace(
        app->screenWidth,
        app->screenHeight
    );

    EndDrawing();
}


void App_Shutdown(void)
{
    Fonts_Unload();
    CloseWindow();

    printf("API Forge closed successfully.\n");
}
