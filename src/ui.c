#include "ui.h"
#include "fonts.h"
#include "request.h"
#include "body_editor.h"
#include "http_async.h"
#include "http_status.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define MAX_REQUEST_TABS 8
#define TAB_WIDTH 138
#define MAX_PENDING_REQUESTS 16

/* Workspace appearance and per-tab state. */
static const UITheme theme = {.background = {15, 23, 42, 255},
                              .surface = {30, 41, 59, 255},
                              .input = {51, 65, 85, 255},
                              .accent = {37, 99, 235, 255},
                              .text = {241, 245, 249, 255},
                              .muted = {148, 163, 184, 255},
                              .border = {71, 85, 105, 255},
                              .success = {74, 222, 128, 255}};
static const Color errorColor = {248, 113, 113, 255};

/* Every tab owns its own input, editor, validation, and scroll state. */
typedef struct
{
    UITextInput url;
    BodyEditor body;
    BodyEditor headers;
    bool editingHeaders;
    RequestState request;
    bool bodyError;
    char bodyMessage[256];
    int responseScroll;
    int number;
    unsigned generation;
    HttpResponse response;
} RequestTab;

static RequestTab tabs[MAX_REQUEST_TABS];
static int tabCount = 0, activeTab = 0, nextTabNumber = 1;
static bool initialized = false;
static UIButton methodButton, sendButton;

typedef struct PendingRequest
{
    HttpAsyncJob *job;
    int tabNumber;
    unsigned generation;
    struct PendingRequest *next;
} PendingRequest;

static PendingRequest *pendingRequests = NULL;

/* Jobs own copied request data. Tabs identify results by number + generation,
 * so a closed or edited tab can never receive an older response. */
/* Background request lifecycle. These functions never wait on active jobs. */
static void CancelTabRequests(const RequestTab *tab)
{
    for (PendingRequest *item = pendingRequests; item; item = item->next)
    {
        if (item->tabNumber == tab->number)
        {
            HttpAsync_Cancel(item->job);
        }
    }
}

static void PollRequests(void)
{
    /* link points to the pointer that owns this list node. Removing a
     * completed job updates that pointer without skipping the next job. */
    PendingRequest **link = &pendingRequests;
    while (*link)
    {
        PendingRequest *item = *link;
        HttpResponse response = {0};
        bool success = false;
        if (!HttpAsync_TakeResult(item->job, &response, &success))
        {
            link = &item->next;
            continue;
        }
        for (int i = 0; i < tabCount; i++)
        {
            RequestTab *tab = &tabs[i];
            if (tab->number == item->tabNumber && tab->generation == item->generation &&
                tab->request.status == REQUEST_LOADING)
            {
                /* Move ownership into the tab; the local copy must not free it. */
                tab->response = response;
                memset(&response, 0, sizeof(response));
                tab->request.status = success ? REQUEST_COMPLETED : REQUEST_ERROR;
                snprintf(tab->request.message, sizeof(tab->request.message), "%s",
                         success ? "Request completed."
                                 : (tab->response.error_message ? tab->response.error_message
                                                                : "Network request failed."));
                break;
            }
        }
        HttpClient_FreeResponse(&response);
        *link = item->next;
        free(item);
    }
}

static void StartRequest(RequestTab *tab)
{
    if (tab->request.status == REQUEST_LOADING)
    {
        return;
    }
    int pendingCount = 0;
    for (PendingRequest *item = pendingRequests; item; item = item->next)
    {
        pendingCount++;
    }
    if (pendingCount >= MAX_PENDING_REQUESTS)
    {
        tab->request.status = REQUEST_ERROR;
        snprintf(tab->request.message, sizeof(tab->request.message),
                 "Previous requests are finishing. Please try again shortly.");
        return;
    }
    char error[REQUEST_MESSAGE_CAPACITY];
    if (!Request_ValidateURL(tab->request.url, error, sizeof(error)))
    {
        tab->request.status = REQUEST_ERROR;
        snprintf(tab->request.message, sizeof(tab->request.message), "%s", error);
        return;
    }
    PendingRequest *item = calloc(1, sizeof(*item));
    if (item == NULL)
    {
        tab->request.status = REQUEST_ERROR;
        snprintf(tab->request.message, sizeof(tab->request.message), "Out of memory.");
        return;
    }
    if (!HttpClient_ValidateHeaders(tab->headers.text, error, sizeof(error)))
    {
        free(item);
        tab->request.status = REQUEST_ERROR;
        snprintf(tab->request.message, sizeof(tab->request.message), "%s", error);
        return;
    }
    item->job = HttpAsync_StartWithHeaders(tab->request.method, tab->request.url, tab->body.text,
                                           tab->headers.text);
    if (item->job == NULL)
    {
        free(item);
        tab->request.status = REQUEST_ERROR;
        snprintf(tab->request.message, sizeof(tab->request.message),
                 "Could not start HTTP request.");
        return;
    }
    item->tabNumber = tab->number;
    item->generation = tab->generation;
    item->next = pendingRequests;
    pendingRequests = item;
    tab->request.status = REQUEST_LOADING;
    snprintf(tab->request.message, sizeof(tab->request.message), "Sending %s request...",
             Request_MethodName(tab->request.method));
}

static void DrawTextWithFont(Font font, const char *s, int x, int y, float size, Color color)
{
    Fonts_DrawText(font, s, (Vector2){(float)x, (float)y}, size, color);
}
static void DrawRegularText(const char *s, int x, int y, float size, Color c)
{
    DrawTextWithFont(Fonts_Get()->regular, s, x, y, size, c);
}
static void DrawSemiboldText(const char *s, int x, int y, float size, Color c)
{
    DrawTextWithFont(Fonts_Get()->semibold, s, x, y, size, c);
}
static void DrawMonospaceText(const char *s, int x, int y, float size, Color c)
{
    DrawTextWithFont(Fonts_Get()->mono, s, x, y, size, c);
}

/* Tab lifecycle. The array index is not a permanent tab identity. */
static void InitializeTab(RequestTab *tab)
{
    memset(tab, 0, sizeof(*tab));
    UI_TextInputInit(&tab->url);
    BodyEditor_Init(&tab->body);
    BodyEditor_Init(&tab->headers);
    tab->headers.placeholder = "Accept: application/json";
    Request_Init(&tab->request);
    tab->number = nextTabNumber++;
}
static void Initialize(void)
{
    UI_ButtonInit(&methodButton, "GET", theme.input, theme.success);
    UI_ButtonInit(&sendButton, "Send", theme.accent, theme.text);
    InitializeTab(&tabs[0]);
    tabCount = 1;
    initialized = true;
}
static RequestTab *GetActiveTab(void)
{
    return &tabs[activeTab];
}
/* Invalidate results before the next frame can collect an older job. */
static void ClearResult(RequestTab *tab)
{
    CancelTabRequests(tab);
    tab->generation++;
    HttpClient_FreeResponse(&tab->response);
    tab->request.status = REQUEST_IDLE;
    tab->request.message[0] = '\0';
    tab->bodyError = false;
    tab->bodyMessage[0] = '\0';
    tab->responseScroll = 0;
}
static void CancelRequest(RequestTab *tab)
{
    ClearResult(tab);
    tab->request.status = REQUEST_CANCELLED;
    snprintf(tab->request.message, sizeof(tab->request.message), "Request cancelled.");
}

/* Switching tabs should not leave an invisible text editor receiving input. */
static void UnfocusTabEditors(RequestTab *tab)
{
    tab->url.focused = false;
    tab->body.focused = false;
    tab->headers.focused = false;
}

static void SwitchTab(int index)
{
    if (index < 0 || index >= tabCount || index == activeTab)
    {
        return;
    }
    UnfocusTabEditors(&tabs[activeTab]);
    activeTab = index;
    UnfocusTabEditors(&tabs[activeTab]);
}
static void AddTab(void)
{
    if (tabCount >= MAX_REQUEST_TABS)
    {
        return;
    }
    UnfocusTabEditors(&tabs[activeTab]);
    InitializeTab(&tabs[tabCount]);
    activeTab = tabCount++;
}
static void CloseTab(int index)
{
    if (index < 0 || index >= tabCount)
    {
        return;
    }
    CancelTabRequests(&tabs[index]);
    HttpClient_FreeResponse(&tabs[index].response);
    if (tabCount == 1)
    {
        /* Keep one empty tab so the workspace is always usable. */
        InitializeTab(&tabs[0]);
        activeTab = 0;
        return;
    }
    for (int i = index; i < tabCount - 1; i++)
    {
        tabs[i] = tabs[i + 1];
    }
    tabCount--;
    if (activeTab > index)
    {
        activeTab--;
    }
    else if (activeTab == index && activeTab >= tabCount)
    {
        activeTab = tabCount - 1;
    }
    UnfocusTabEditors(&tabs[activeTab]);
}
/* Workspace drawing and input handling, in screen order. */
static bool Clicked(Rectangle r)
{
    return IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), r);
}
static void DrawHeader(int width)
{
    DrawRectangle(0, 0, width, 65, theme.surface);
    DrawSemiboldText("API FORGE", 24, 18, 26, theme.text);
    DrawRegularText("Desktop API Testing Platform", 225, 25, 16, theme.muted);
    DrawRegularText("v1.0", width - 75, 24, 16, theme.muted);
    DrawLine(0, 64, width, 64, theme.border);
}
static void DrawSidebar(int height)
{
    DrawRectangle(0, 65, 240, height - 95, theme.surface);
    DrawSemiboldText("WORKSPACE", 20, 95, 17, theme.muted);
    Rectangle add = {15, 140, 210, 42};
    bool hover = CheckCollisionPointRec(GetMousePosition(), add);
    DrawRectangleRec(add, hover ? theme.accent : theme.input);
    DrawRegularText("+ New Request", 28, 150, 17, theme.text);
    if (Clicked(add))
    {
        AddTab();
    }
    DrawLine(15, 205, 225, 205, theme.border);
    DrawSemiboldText("HISTORY", 20, 230, 17, theme.muted);
    DrawRegularText("No requests yet", 20, 265, 15, theme.muted);
    DrawLine(239, 65, 239, height - 30, theme.border);
}
static void DrawTabs(int width)
{
    const int x0 = 270, y = 77, h = 34;
    const int available = width - x0 - 35;
    /* Fit tabs in the workspace, keeping the plus button visible. */
    int tabW = (available - 39) / MAX_REQUEST_TABS;
    if (tabW > TAB_WIDTH)
    {
        tabW = TAB_WIDTH;
    }
    if (tabW < 68)
    {
        tabW = 68;
    }
    Vector2 mouse = GetMousePosition();
    bool pressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    int action = 0, target = -1; /* 1 switch, 2 close, 3 add */
    for (int i = 0; i < tabCount; i++)
    {
        int x = x0 + i * tabW;
        Rectangle tab = {(float)x, (float)y, (float)(tabW - 3), (float)h};
        bool active = (i == activeTab);
        bool hover = CheckCollisionPointRec(mouse, tab);
        DrawRectangleRec(tab, active ? theme.input : (hover ? theme.surface : theme.background));
        DrawRectangleLinesEx(tab, 1, active ? theme.accent : theme.border);
        char label[48];
        snprintf(label, sizeof(label), "%s %d%s", Request_MethodName(tabs[i].request.method),
                 tabs[i].number, tabs[i].request.status == REQUEST_LOADING ? " *" : "");
        BeginScissorMode(x + 6, y + 4, tabW - 30, h - 8);
        DrawMonospaceText(label, x + 7, y + 9, 13, active ? theme.text : theme.muted);
        EndScissorMode();
        Rectangle close = {(float)(x + tabW - 26), (float)(y + 5), 19, 24};
        DrawRegularText("x", (int)close.x + 5, y + 9, 14, theme.muted);
        if (pressed && CheckCollisionPointRec(mouse, close))
        {
            action = 2;
            target = i;
        }
        else if (pressed && hover && action == 0)
        {
            action = 1;
            target = i;
        }
    }
    int plusX = x0 + tabCount * tabW;
    Rectangle plus = {(float)plusX, (float)y, 33, (float)h};
    DrawRectangleRec(plus, CheckCollisionPointRec(mouse, plus) ? theme.accent : theme.input);
    DrawRectangleLinesEx(plus, 1, theme.border);
    DrawSemiboldText("+", plusX + 10, y + 4, 22, theme.text);
    if (pressed && CheckCollisionPointRec(mouse, plus))
    {
        action = 3;
    }
    if (action == 2)
    {
        CloseTab(target);
    }
    else if (action == 1)
    {
        SwitchTab(target);
    }
    else if (action == 3)
    {
        AddTab();
    }
}
/* Called only for Send; Cancel follows a separate path. */
static void SendEditedRequest(RequestTab *tab)
{
    ClearResult(tab);
    if (tab->request.method == HTTP_METHOD_POST &&
        !BodyEditor_CheckJSON(tab->body.text, tab->bodyMessage, (int)sizeof(tab->bodyMessage)))
    {
        tab->bodyError = true;
        tab->request.status = REQUEST_ERROR;
        snprintf(tab->request.message, sizeof(tab->request.message), "%s", tab->bodyMessage);
        return;
    }
    StartRequest(tab);
}

static void DrawRequestEditor(int width)
{
    RequestTab *tab = GetActiveTab();
    const int x = 270, contentWidth = width - 300;
    DrawSemiboldText("Request Editor", x, 119, 19, theme.text);
    Rectangle method = {(float)x, 154, 100, 44};
    Rectangle url = {(float)(x + 110), 154, (float)(contentWidth - 250), 44};
    Rectangle send = {(float)(width - 170), 154, 140, 44};
    methodButton.label = Request_MethodName(tab->request.method);
    if (UI_ButtonUpdate(&methodButton, method))
    {
        Request_SetMethod(&tab->request, tab->request.method == HTTP_METHOD_GET ? HTTP_METHOD_POST
                                                                                : HTTP_METHOD_GET);
        ClearResult(tab);
        methodButton.label = Request_MethodName(tab->request.method);
    }
    UI_TextInputUpdate(&tab->url, url);
    if (strcmp(tab->request.url, tab->url.text) != 0)
    {
        Request_SetURL(&tab->request, tab->url.text);
        ClearResult(tab);
    }
    sendButton.label = tab->request.status == REQUEST_LOADING ? "Cancel" : "Send";
    if (UI_ButtonUpdate(&sendButton, send))
    {
        if (tab->request.status == REQUEST_LOADING)
        {
            CancelRequest(tab);
        }
        else
        {
            SendEditedRequest(tab);
        }
    }
    sendButton.label = tab->request.status == REQUEST_LOADING ? "Cancel" : "Send";
    UI_ButtonDraw(&methodButton);
    UI_TextInputDraw(&tab->url, "Enter request URL...");
    UI_ButtonDraw(&sendButton);
}
static void DrawBodyEditor(int width)
{
    RequestTab *tab = GetActiveTab();
    const int x = 270;
    Rectangle bodyTab = {(float)x, 213, 130, 32};
    Rectangle headersTab = {(float)(x + 140), 213, 130, 32};
    if (Clicked(bodyTab) || Clicked(headersTab))
    {
        tab->editingHeaders = Clicked(headersTab);
        tab->body.focused = false;
        tab->headers.focused = false;
    }
    DrawRectangleRec(bodyTab, tab->editingHeaders ? theme.surface : theme.input);
    DrawRectangleRec(headersTab, tab->editingHeaders ? theme.input : theme.surface);
    DrawSemiboldText("Body", x + 12, 219, 18, theme.text);
    DrawSemiboldText("Headers", x + 152, 219, 18, theme.text);
    DrawRegularText(
        tab->editingHeaders
            ? "One Name: Value per line"
            : (tab->request.method == HTTP_METHOD_GET ? "GET sends no body" : "JSON request body"),
        x + 285, 222, 13, theme.muted);
    Rectangle bounds = {(float)x, 250, (float)(width - 300), 150};
    BodyEditor *editor = tab->editingHeaders ? &tab->headers : &tab->body;
    char old[BODY_CAPACITY];
    memcpy(old, editor->text, sizeof(old));
    BodyEditor_Update(editor, bounds);
    if (strcmp(old, editor->text) != 0)
    {
        ClearResult(tab);
    }
    BodyEditor_Draw(editor);
}
/* Response text layout and rendering. */
static int CountLines(const char *s)
{
    int count = 1;
    for (; *s; s++)
    {
        if (*s == '\n')
        {
            count++;
        }
    }
    return count;
}
static void DrawLines(const char *text, int x, int y, int lineHeight, Color color)
{
    while (1)
    {
        const char *end = strchr(text, '\n');
        size_t lineLength = end ? (size_t)(end - text) : strlen(text);
        char line[1024];
        if (lineLength >= sizeof(line))
        {
            lineLength = sizeof(line) - 1;
        }
        memcpy(line, text, lineLength);
        line[lineLength] = '\0';
        if (lineLength > 0 && line[lineLength - 1] == '\r')
        {
            line[lineLength - 1] = '\0';
        }
        DrawMonospaceText(line, x, y, 15, color);
        if (!end)
        {
            break;
        }
        text = end + 1;
        y += lineHeight;
    }
}
/* Wrap diagnostics to the panel instead of clipping long libcurl messages. */
static int DrawWrappedMessage(const char *text, int x, int y, int width, Color color)
{
    if (!text)
    {
        return y;
    }
    const char *cursor = text;
    while (*cursor)
    {
        char line[256];
        int count = 0, lastSpace = -1;
        while (cursor[count] && cursor[count] != '\n' && count < 254)
        {
            line[count] = cursor[count];
            line[count + 1] = '\0';
            if (MeasureTextEx(Fonts_Get()->regular, line, 16, 1).x > width && count > 0)
            {
                break;
            }
            if (cursor[count] == ' ')
            {
                lastSpace = count;
            }
            count++;
        }
        if (cursor[count] && cursor[count] != '\n' && lastSpace > 0)
        {
            count = lastSpace;
        }
        if (count == 0)
        {
            count = 1;
        }
        memcpy(line, cursor, (size_t)count);
        line[count] = '\0';
        DrawRegularText(line, x, y, 16, color);
        y += 23;
        cursor += count;
        while (*cursor == ' ' || *cursor == '\n')
        {
            cursor++;
        }
    }
    return y;
}
static void DrawResponseViewer(int width, int height)
{
    RequestTab *tab = GetActiveTab();
    const int x = 270, panelWidth = width - 300, y = 455, panelHeight = height - y - 55;
    DrawSemiboldText("Response", x, 425, 20, theme.text);
    if (panelHeight <= 2)
    {
        return;
    }
    DrawRectangle(x, y, panelWidth, panelHeight, theme.surface);
    DrawRectangleLines(x, y, panelWidth, panelHeight, theme.border);
    if (tab->request.status == REQUEST_IDLE)
    {
        BeginScissorMode(x + 1, y + 1, panelWidth - 2, panelHeight - 2);
        DrawMonospaceText("Response will appear here...", x + 20, y + 20, 17, theme.muted);
        EndScissorMode();
        return;
    }
    if (tab->request.status == REQUEST_CANCELLED)
    {
        DrawMonospaceText("Request cancelled. Edit or send another request.", x + 20, y + 20, 15,
                          theme.muted);
        return;
    }
    if (tab->request.status == REQUEST_LOADING)
    {
        BeginScissorMode(x + 1, y + 1, panelWidth - 2, panelHeight - 2);
        DrawSemiboldText(tab->request.message, x + 20, y + 20, 19, theme.muted);
        EndScissorMode();
        return;
    }
    if (tab->request.status == REQUEST_ERROR)
    {
        BeginScissorMode(x + 1, y + 1, panelWidth - 2, panelHeight - 2);
        DrawSemiboldText(tab->bodyError ? "JSON Body Error"
                                        : (tab->response.error != HTTP_ERROR_NONE
                                               ? HttpClient_ErrorTitle(tab->response.error)
                                               : "Validation Error"),
                         x + 20, y + 20, 19, errorColor);
        const char *message =
            tab->response.error_message ? tab->response.error_message : tab->request.message;
        int nextY = DrawWrappedMessage(message, x + 20, y + 55, panelWidth - 40, theme.text);
        if (tab->response.error_detail)
        {
            DrawWrappedMessage(tab->response.error_detail, x + 20, nextY + 10, panelWidth - 40,
                               theme.muted);
        }
        EndScissorMode();
        return;
    }
    const char *bodyText = tab->response.body ? tab->response.body : "";
    const char *headers = tab->response.headers ? tab->response.headers : "";
    const int headerHeight = 57, lineHeight = 23, innerX = x + 20,
              visibleHeight = panelHeight - headerHeight - 12;
    int contentHeight = 12 + 30 + CountLines(headers) * lineHeight + 20 + 30 +
                        CountLines(bodyText) * lineHeight + 20;
    int maxScroll = contentHeight - visibleHeight;
    if (maxScroll < 0)
    {
        maxScroll = 0;
    }
    Rectangle panel = {(float)x, (float)y, (float)panelWidth, (float)panelHeight};
    if (CheckCollisionPointRec(GetMousePosition(), panel))
    {
        tab->responseScroll -= (int)(GetMouseWheelMove() * 35.0f);
    }
    if (tab->responseScroll < 0)
    {
        tab->responseScroll = 0;
    }
    if (tab->responseScroll > maxScroll)
    {
        tab->responseScroll = maxScroll;
    }
    BeginScissorMode(x + 1, y + 1, panelWidth - 2, panelHeight - 2);
    char statusLabel[64];
    snprintf(statusLabel, sizeof(statusLabel), "HTTP %ld %s", tab->response.status_code,
             HttpStatus_Reason(tab->response.status_code));
    DrawSemiboldText(statusLabel, innerX, y + 15, 20,
                     !HttpStatus_IsSuccess(tab->response.status_code) ? errorColor : theme.success);
    DrawRegularText("LIVE RESPONSE", x + panelWidth - 175, y + 20, 13, theme.muted);
    DrawLine(innerX, y + headerHeight - 1, x + panelWidth - 20, y + headerHeight - 1, theme.border);
    EndScissorMode();
    if (visibleHeight <= 0)
    {
        return;
    }
    BeginScissorMode(innerX, y + headerHeight, panelWidth - 40, visibleHeight);
    int lineY = y + headerHeight + 12 - tab->responseScroll;
    DrawSemiboldText("Headers", innerX, lineY, 16, theme.text);
    lineY += 30;
    DrawLines(headers, innerX, lineY, lineHeight, theme.text);
    lineY += CountLines(headers) * lineHeight + 20;
    DrawSemiboldText("Body", innerX, lineY, 16, theme.text);
    lineY += 30;
    DrawLines(bodyText, innerX, lineY, lineHeight, theme.text);
    EndScissorMode();
}
static void DrawStatusBar(int width, int height)
{
    RequestTab *tab = GetActiveTab();
    DrawRectangle(0, height - 30, width, 30, theme.surface);
    DrawLine(0, height - 30, width, height - 30, theme.border);
    const char *status = "API Forge | Ready";
    Color color = theme.muted;
    if (tab->request.status == REQUEST_ERROR)
    {
        status = tab->bodyError ? "API Forge | JSON body error"
                                : (tab->response.error_message ? "API Forge | Network error"
                                                               : "API Forge | Request error");
        color = errorColor;
    }
    else if (tab->request.status == REQUEST_CANCELLED)
    {
        status = "API Forge | Request cancelled";
    }
    else if (tab->request.status == REQUEST_LOADING)
    {
        status = tab->request.method == HTTP_METHOD_POST ? "API Forge | Sending POST request..."
                                                         : "API Forge | Sending GET request...";
    }
    else if (tab->request.status == REQUEST_COMPLETED)
    {
        status = tab->request.method == HTTP_METHOD_POST ? "API Forge | Live POST completed"
                                                         : "API Forge | Live GET completed";
        color = theme.success;
    }
    DrawRegularText(status, 20, height - 23, 14, color);
}
/* Public workspace entry points, called by app.c. */
void UI_DrawWorkspace(int width, int height)
{
    if (!initialized)
    {
        Initialize();
    }
    PollRequests();
    ClearBackground(theme.background);
    DrawHeader(width);
    DrawSidebar(height);
    DrawTabs(width);
    DrawRequestEditor(width);
    DrawBodyEditor(width);
    DrawResponseViewer(width, height);
    DrawStatusBar(width, height);
}

void UI_Shutdown(void)
{
    /* Signal every worker first so shutdown does not wait serially on timeouts. */
    for (PendingRequest *item = pendingRequests; item; item = item->next)
    {
        HttpAsync_Cancel(item->job);
    }
    while (pendingRequests != NULL)
    {
        PendingRequest *item = pendingRequests;
        pendingRequests = item->next;
        HttpAsync_Dispose(item->job);
        free(item);
    }
    for (int i = 0; i < tabCount; i++)
    {
        HttpClient_FreeResponse(&tabs[i].response);
    }
}
