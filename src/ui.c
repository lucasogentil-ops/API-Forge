
#include "ui.h"
#include "fonts.h"
#include "request.h"
#include "body_editor.h"

#include <stdio.h>
#include <string.h>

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

static const Color errorColor = {248, 113, 113, 255};

static UIButton methodButton;
static UIButton sendButton;
static UITextInput urlInput;
static BodyEditor bodyEditor;
static RequestState request;

static bool controlsInitialized = false;
static bool bodyError = false;
static char bodyMessage[256] = {0};

static int responseScroll = 0;

static void DrawUIRegular(
    const char *text, int x, int y,
    float size, Color color
)
{
    Fonts_DrawText(
        Fonts_Get()->regular,
        text,
        (Vector2){(float)x, (float)y},
        size, color
    );
}

static void DrawUISemibold(
    const char *text, int x, int y,
    float size, Color color
)
{
    Fonts_DrawText(
        Fonts_Get()->semibold,
        text,
        (Vector2){(float)x, (float)y},
        size, color
    );
}

static void DrawUIMono(
    const char *text, int x, int y,
    float size, Color color
)
{
    Fonts_DrawText(
        Fonts_Get()->mono,
        text,
        (Vector2){(float)x, (float)y},
        size, color
    );
}

static void ClearPreviousResult(void)
{
    request.status = REQUEST_IDLE;
    request.message[0] = '\0';
    bodyError = false;
    bodyMessage[0] = '\0';
    responseScroll = 0;
}

static void InitializeControls(void)
{
    UI_ButtonInit(
        &methodButton, "GET",
        theme.input, theme.success
    );

    UI_ButtonInit(
        &sendButton, "Send",
        theme.accent, theme.text
    );

    UI_TextInputInit(&urlInput);
    BodyEditor_Init(&bodyEditor);
    Request_Init(&request);

    controlsInitialized = true;
}

static void DrawHeader(int width)
{
    DrawRectangle(0, 0, width, 65, theme.surface);

    DrawUISemibold(
        "API FORGE", 24, 18, 26, theme.text
    );

    DrawUIRegular(
        "Desktop API Testing Platform",
        225, 25, 16, theme.muted
    );

    DrawUIRegular(
        "v0.1", width - 75, 24, 16, theme.muted
    );

    DrawLine(0, 64, width, 64, theme.border);
}

static void DrawSidebar(int height)
{
    DrawRectangle(
        0, 65, 240, height - 95, theme.surface
    );

    DrawUISemibold(
        "WORKSPACE", 20, 95, 17, theme.muted
    );

    DrawRectangle(
        15, 140, 210, 42, theme.input
    );

    DrawUIRegular(
        "+ New Request", 28, 150, 17, theme.text
    );

    DrawLine(15, 205, 225, 205, theme.border);

    DrawUISemibold(
        "HISTORY", 20, 230, 17, theme.muted
    );

    DrawUIRegular(
        "No requests yet", 20, 265, 15, theme.muted
    );

    DrawLine(
        239, 65, 239, height - 30, theme.border
    );
}

static void DrawRequestEditor(int width)
{
    const int contentX = 270;
    const int contentWidth = width - 300;

    DrawUISemibold(
        "New Request", contentX, 90, 22, theme.text
    );

    Rectangle methodBounds = {
        (float)contentX, 135, 100, 48
    };

    Rectangle urlBounds = {
        (float)(contentX + 110),
        135,
        (float)(contentWidth - 250),
        48
    };

    Rectangle sendBounds = {
        (float)(width - 170), 135, 140, 48
    };

    if (UI_ButtonUpdate(&methodButton, methodBounds))
    {
        HttpMethod nextMethod =
            request.method == HTTP_METHOD_GET
                ? HTTP_METHOD_POST
                : HTTP_METHOD_GET;

        Request_SetMethod(&request, nextMethod);

        methodButton.label =
            Request_MethodName(request.method);

        ClearPreviousResult();
    }

    UI_TextInputUpdate(&urlInput, urlBounds);

    if (strcmp(request.url, urlInput.text) != 0)
    {
        Request_SetURL(&request, urlInput.text);
        ClearPreviousResult();
    }

    if (UI_ButtonUpdate(&sendButton, sendBounds))
    {
        bodyError = false;
        bodyMessage[0] = '\0';
        responseScroll = 0;

        if (Request_SendMock(&request) &&
            request.method == HTTP_METHOD_POST)
        {
            if (!BodyEditor_CheckJSON(
                bodyEditor.text,
                bodyMessage,
                (int)sizeof(bodyMessage)
            ))
            {
                bodyError = true;
                request.status = REQUEST_ERROR;

                snprintf(
                    request.message,
                    sizeof(request.message),
                    "%s",
                    bodyMessage
                );
            }
        }
    }

    UI_ButtonDraw(&methodButton);

    UI_TextInputDraw(
        &urlInput, "Enter request URL..."
    );

    UI_ButtonDraw(&sendButton);
}

static void DrawBodyEditor(int width)
{
    const int contentX = 270;
    const int contentWidth = width - 300;

    DrawUISemibold(
        "Request Body",
        contentX, 215, 20, theme.text
    );

    if (request.method == HTTP_METHOD_GET)
    {
        DrawUIRegular(
            "GET requests do not use a body in this prototype",
            contentX + 155, 220, 13, theme.muted
        );
    }

    Rectangle editorBounds = {
        (float)contentX, 250,
        (float)contentWidth, 150
    };

    char previousText[BODY_CAPACITY];

    memcpy(
        previousText,
        bodyEditor.text,
        sizeof(previousText)
    );

    BodyEditor_Update(&bodyEditor, editorBounds);

    if (strcmp(previousText, bodyEditor.text) != 0)
    {
        ClearPreviousResult();
    }

    BodyEditor_Draw(&bodyEditor);
}

/*
 * Draw multiple lines of text, one line at a time.
 * The response panel clips content using scissor mode.
 */
static int DrawResponseLines(
    const char *text,
    int x, int y,
    int lineHeight,
    Color color
)
{
    int lineCount = 0;
    const char *start = text;

    while (1)
    {
        const char *end = strchr(start, '\n');

        char line[1024];
        size_t length = end
            ? (size_t)(end - start)
            : strlen(start);

        if (length >= sizeof(line))
        {
            length = sizeof(line) - 1;
        }

        memcpy(line, start, length);
        line[length] = '\0';

        DrawUIMono(
            line,
            x,
            y + lineCount * lineHeight,
            15,
            color
        );

        lineCount++;

        if (end == NULL)
        {
            break;
        }

        start = end + 1;
    }

    return lineCount;
}

static void DrawResponseViewer(int width, int height)
{
    const int contentX = 270;
    const int contentWidth = width - 300;
    const int responseY = 455;
    const int responseHeight = height - responseY - 55;

    DrawUISemibold(
        "Response", contentX, 425, 20, theme.text
    );

    DrawRectangle(
        contentX, responseY,
        contentWidth, responseHeight,
        theme.surface
    );

    DrawRectangleLines(
        contentX, responseY,
        contentWidth, responseHeight,
        theme.border
    );

    Rectangle panel = {
        (float)contentX,
        (float)responseY,
        (float)contentWidth,
        (float)responseHeight
    };

    if (request.status == REQUEST_IDLE)
    {
        BeginScissorMode(
            contentX + 1,
            responseY + 1,
            contentWidth - 2,
            responseHeight - 2
        );

        DrawUIMono(
            "Response will appear here...",
            contentX + 20, responseY + 20,
            17, theme.muted
        );

        EndScissorMode();
        return;
    }

    if (request.status == REQUEST_ERROR)
    {
        BeginScissorMode(
            contentX + 1,
            responseY + 1,
            contentWidth - 2,
            responseHeight - 2
        );

        DrawUISemibold(
            bodyError
                ? "JSON Body Error"
                : "Validation Error",
            contentX + 20,
            responseY + 20,
            19,
            errorColor
        );

        DrawUIRegular(
            request.message,
            contentX + 20,
            responseY + 55,
            16,
            theme.text
        );

        EndScissorMode();
        return;
    }

    const bool isPost =
        request.method == HTTP_METHOD_POST;

    const char *statusText = isPost
        ? "201 Created"
        : "200 OK";

    const char *mockJSON = isPost
        ? "{\n"
          "  \"success\": true,\n"
          "  \"method\": \"POST\",\n"
          "  \"message\": \"Mock resource created\",\n"
          "  \"id\": 101,\n"
          "  \"status\": 201\n"
          "}"
        : "{\n"
          "  \"success\": true,\n"
          "  \"method\": \"GET\",\n"
          "  \"message\": \"Mock response generated\",\n"
          "  \"data\": {\n"
          "    \"id\": 1,\n"
          "    \"title\": \"API Forge sample\"\n"
          "  },\n"
          "  \"status\": 200\n"
          "}";

    const int lineHeight = 23;
    const int headerHeight = 57;
    const int innerX = contentX + 20;
    const int innerWidth = contentWidth - 40;

    /*
     * Count lines to calculate the available
     * vertical scrolling distance.
     */
    int jsonLines = 1;

    for (const char *p = mockJSON; *p != '\0'; p++)
    {
        if (*p == '\n')
        {
            jsonLines++;
        }
    }

    const int bodyTop = responseY + headerHeight;
    const int visibleHeight =
        responseHeight - headerHeight - 12;

    const int contentHeight =
        32 + 23 + 32 + jsonLines * lineHeight + 20;

    int maxScroll = contentHeight - visibleHeight;

    if (maxScroll < 0)
    {
        maxScroll = 0;
    }

    if (CheckCollisionPointRec(GetMousePosition(), panel))
    {
        float wheel = GetMouseWheelMove();

        if (wheel != 0.0f)
        {
            responseScroll -= (int)(wheel * 35.0f);
        }
    }

    if (responseScroll < 0)
    {
        responseScroll = 0;
    }

    if (responseScroll > maxScroll)
    {
        responseScroll = maxScroll;
    }

    /*
     * Fixed status header.
     */
    BeginScissorMode(
        contentX + 1,
        responseY + 1,
        contentWidth - 2,
        responseHeight - 2
    );

    DrawUISemibold(
        statusText,
        innerX,
        responseY + 15,
        20,
        theme.success
    );

    DrawUIRegular(
        "MOCK RESPONSE",
        contentX + contentWidth - 175,
        responseY + 20,
        13,
        theme.muted
    );

    DrawLine(
        innerX,
        responseY + headerHeight - 1,
        contentX + contentWidth - 20,
        responseY + headerHeight - 1,
        theme.border
    );

    EndScissorMode();

    if (visibleHeight <= 0)
    {
        return;
    }

    /*
     * Scrollable headers and JSON body.
     */
    BeginScissorMode(
        innerX,
        bodyTop,
        innerWidth,
        visibleHeight
    );

    int y = bodyTop + 12 - responseScroll;

    DrawUISemibold(
        "Headers",
        innerX,
        y,
        16,
        theme.text
    );

    y += 32;

    DrawUIMono(
        "Content-Type: application/json",
        innerX,
        y,
        15,
        theme.muted
    );

    y += 23;

    DrawUIMono(
        "X-API-Forge-Mock: true",
        innerX,
        y,
        15,
        theme.muted
    );

    y += 32;

    DrawUISemibold(
        "Body",
        innerX,
        y,
        16,
        theme.text
    );

    y += 30;

    DrawResponseLines(
        mockJSON,
        innerX,
        y,
        lineHeight,
        theme.text
    );

    EndScissorMode();
}

static void DrawStatusBar(int width, int height)
{
    DrawRectangle(
        0, height - 30,
        width, 30, theme.surface
    );

    DrawLine(
        0, height - 30,
        width, height - 30,
        theme.border
    );

    const char *statusText = "API Forge | Ready";
    Color statusColor = theme.muted;

    if (request.status == REQUEST_ERROR)
    {
        statusText = bodyError
            ? "API Forge | JSON body error"
            : "API Forge | Invalid URL";

        statusColor = errorColor;
    }
    else if (request.status == REQUEST_VALIDATED)
    {
        statusText = request.method == HTTP_METHOD_POST
            ? "API Forge | Mock 201 Created"
            : "API Forge | Mock 200 OK";

        statusColor = theme.success;
    }

    DrawUIRegular(
        statusText,
        20,
        height - 23,
        14,
        statusColor
    );
}

void UI_DrawWorkspace(int width, int height)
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
    DrawStatusBar(width, height);
}
