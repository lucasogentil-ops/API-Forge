
#include "ui.h"
#include "fonts.h"

static const UITheme theme = {
    .background = {15, 23, 42, 255},
    .surface    = {30, 41, 59, 255},
    .input      = {51, 65, 85, 255},
    .accent     = {37, 99, 235, 255},
    .text       = {241, 245, 249, 255},
    .muted      = {148, 163, 184, 255},
    .border     = {71, 85, 105, 255},
    .success    = {74, 222, 128, 255}
};

static UIButton methodButton;
static UIButton sendButton;
static UITextInput urlInput;

static bool controlsInitialized = false;
static bool usePost = false;
static bool sendClicked = false;

static void DrawUIRegular(
    const char *text,
    int x,
    int y,
    float size,
    Color color
)
{
    Fonts_DrawText(
        Fonts_Get()->regular,
        text,
        (Vector2){(float)x, (float)y},
        size,
        color
    );
}

static void DrawUISemibold(
    const char *text,
    int x,
    int y,
    float size,
    Color color
)
{
    Fonts_DrawText(
        Fonts_Get()->semibold,
        text,
        (Vector2){(float)x, (float)y},
        size,
        color
    );
}

static void DrawUIMono(
    const char *text,
    int x,
    int y,
    float size,
    Color color
)
{
    Fonts_DrawText(
        Fonts_Get()->mono,
        text,
        (Vector2){(float)x, (float)y},
        size,
        color
    );
}

static void InitializeControls(void)
{
    UI_ButtonInit(
        &methodButton,
        "GET",
        theme.input,
        theme.success
    );

    UI_ButtonInit(
        &sendButton,
        "Send",
        theme.accent,
        theme.text
    );

    UI_TextInputInit(&urlInput);

    controlsInitialized = true;
}

static void DrawHeader(int width)
{
    DrawRectangle(
        0, 0,
        width, 65,
        theme.surface
    );

    DrawUISemibold(
        "API FORGE",
        24, 18, 26,
        theme.text
    );

    DrawUIRegular(
        "Desktop API Testing Platform",
        225, 25, 16,
        theme.muted
    );

    DrawUIRegular(
        "v0.1",
        width - 75, 24, 16,
        theme.muted
    );

    DrawLine(
        0, 64,
        width, 64,
        theme.border
    );
}

static void DrawSidebar(int height)
{
    const int sidebarWidth = 240;

    DrawRectangle(
        0, 65,
        sidebarWidth, height - 95,
        theme.surface
    );

    DrawUISemibold(
        "WORKSPACE",
        20, 95, 17,
        theme.muted
    );

    DrawRectangle(
        15, 140,
        210, 42,
        theme.input
    );

    DrawUIRegular(
        "+ New Request",
        28, 150, 17,
        theme.text
    );

    DrawLine(
        15, 205,
        225, 205,
        theme.border
    );

    DrawUISemibold(
        "HISTORY",
        20, 230, 17,
        theme.muted
    );

    DrawUIRegular(
        "No requests yet",
        20, 265, 15,
        theme.muted
    );

    DrawLine(
        239, 65,
        239, height - 30,
        theme.border
    );
}

static void DrawRequestEditor(int width)
{
    const int contentX = 270;
    const int contentWidth = width - 300;

    DrawUISemibold(
        "New Request",
        contentX, 90, 22,
        theme.text
    );

    Rectangle methodBounds = {
        (float)contentX,
        135,
        100,
        48
    };

    Rectangle urlBounds = {
        (float)(contentX + 110),
        135,
        (float)(contentWidth - 250),
        48
    };

    Rectangle sendBounds = {
        (float)(width - 170),
        135,
        140,
        48
    };

    if (UI_ButtonUpdate(
        &methodButton,
        methodBounds
    ))
    {
        usePost = !usePost;

        methodButton.label =
            usePost ? "POST" : "GET";
    }

    UI_TextInputUpdate(
        &urlInput,
        urlBounds
    );

    if (UI_ButtonUpdate(
        &sendButton,
        sendBounds
    ))
    {
        sendClicked = true;
    }

    UI_ButtonDraw(&methodButton);

    UI_TextInputDraw(
        &urlInput,
        "Enter request URL..."
    );

    UI_ButtonDraw(&sendButton);
}

static void DrawBodyEditor(int width)
{
    const int contentX = 270;
    const int contentWidth = width - 300;

    DrawUISemibold(
        "Request Body",
        contentX, 215, 20,
        theme.text
    );

    DrawRectangle(
        contentX, 250,
        contentWidth, 150,
        theme.surface
    );

    DrawRectangleLines(
        contentX, 250,
        contentWidth, 150,
        theme.border
    );

    DrawUIMono(
        "JSON request body...",
        contentX + 20,
        270,
        16,
        theme.muted
    );
}

static void DrawResponseViewer(
    int width,
    int height
)
{
    const int contentX = 270;
    const int contentWidth = width - 300;
    const int responseY = 455;
    const int responseHeight =
        height - responseY - 55;

    DrawUISemibold(
        "Response",
        contentX, 425, 20,
        theme.text
    );

    DrawRectangle(
        contentX,
        responseY,
        contentWidth,
        responseHeight,
        theme.surface
    );

    DrawRectangleLines(
        contentX,
        responseY,
        contentWidth,
        responseHeight,
        theme.border
    );

    DrawUIMono(
        "Response will appear here...",
        contentX + 20,
        responseY + 20,
        16,
        theme.muted
    );
}

static void DrawStatusBar(
    int width,
    int height
)
{
    DrawRectangle(
        0,
        height - 30,
        width,
        30,
        theme.surface
    );

    DrawLine(
        0,
        height - 30,
        width,
        height - 30,
        theme.border
    );

    DrawUIRegular(
        "API Forge | Ready",
        20,
        height - 23,
        14,
        theme.muted
    );
}

void UI_DrawWorkspace(
    int width,
    int height
)
{
    if (!controlsInitialized)
    {
        InitializeControls();
    }

    ClearBackground(theme.background);

    DrawHeader(width);
    DrawSidebar(height);
    DrawRequestEditor(width);
    DrawBodyEditor(width);
    DrawResponseViewer(width, height);

    if (sendClicked)
    {
        DrawUIMono(
            "Send clicked - HTTP coming in Milestone 2",
            290,
            500,
            16,
            theme.success
        );
    }

    DrawStatusBar(width, height);
}
