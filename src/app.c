
#include "app.h"
#include "ui.h"
#include "fonts.h"
#include "http_client.h"

#include <stdio.h>

void App_Init(AppState *app)
{
    app->screenWidth = APP_WIDTH;
    app->screenHeight = APP_HEIGHT;
    app->elapsedTime = 0.0f;

    app->backgroundColor = (Color){15, 23, 42, 255};

    // Initialize libcurl before starting HTTP requests.
    if (!HttpClient_Init())
    {
        fprintf(stderr, "Failed to initialize libcurl.\n");
    }

    // Configure the window before initialization.
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);

    // Create the API Forge window.
    InitWindow(APP_WIDTH, APP_HEIGHT, APP_TITLE);

    // --------------------------------------------------
    // LOAD APPLICATION FONTS
    // --------------------------------------------------

    if (!Fonts_Load())
    {
        TraceLog(
            LOG_WARNING,
            "Custom fonts unavailable."
        );
    }

    // Set minimum window dimensions.
    SetWindowMinSize(APP_MIN_WIDTH, APP_MIN_HEIGHT);

    // Run the application at 60 FPS.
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
    // Finish and release background HTTP requests first.
    UI_Shutdown();

    // Release custom fonts.
    Fonts_Unload();

    // Close the Raylib window.
    CloseWindow();

    // Shut down libcurl after HTTP workers finish.
    HttpClient_Shutdown();

    printf("API Forge closed successfully.\n");
}
