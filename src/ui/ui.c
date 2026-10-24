#include "ui.h"
#include "fonts.h"
#include "request.h"
#include "body_editor.h"
#include "http_async.h"
#include "http_status.h"
#include "request_store.h"
#include "query_params.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "json_formatter.h"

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
    BodyEditor params;
    int editorMode; /* 0 body, 1 headers, 2 params */
    bool editingHeaders;
    RequestState request;
    bool bodyError;
    char bodyMessage[256];
    int responseScroll;
    int number;
    unsigned generation;
    HttpResponse response;
    char *formattedResponse;
    long timeout_ms; /* AF-029: per-tab timeout */
    double copiedUntil;
} RequestTab;

static RequestTab tabs[MAX_REQUEST_TABS];
static int tabCount = 0, activeTab = 0, nextTabNumber = 1;
static bool initialized = false;
static UIButton methodButton, sendButton;
static UITextInput saveName, collectionName;
static int selectedCollection = -1;
static int sidebarScroll = 0;
/* Context menu: 1 collection, 2 saved request. */
static int contextKind = 0, contextIndex = -1;
static int contextX = 12, contextY = 350;
/* Modal action: 1 rename, 2 confirm delete. */
static int contextAction = 0;
static int actionKind = 0, actionIndex = -1;
static UITextInput renameInput;
static char uiNotice[160];
/* AF-030: High-visibility export/import notification. */
static char transferNotice[192];
static bool transferNoticeSuccess = false;
static double transferNoticeUntil = 0.0;

static void ShowTransferNotice(bool success, const char *message)
{
    transferNoticeSuccess = success;
    snprintf(transferNotice, sizeof(transferNotice), "%s", message);
    transferNoticeUntil = GetTime() + 5.0;
}

static char effectiveUrl[4096];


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
                Store_AddHistory(tab->request.method, tab->request.url, success ? response.status_code : 0);
                /* Move ownership into the tab; the local copy must not free it. */
                tab->response = response;
                memset(&response, 0, sizeof(response));
                JsonFormatter_Free(tab->formattedResponse);
                tab->formattedResponse = NULL;
                if (success && tab->response.body != NULL)
                {
                    tab->formattedResponse = JsonFormatter_Format(tab->response.body);
                }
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
    if (!Params_BuildURL(tab->request.url, tab->params.text, effectiveUrl, sizeof(effectiveUrl))) { tab->request.status = REQUEST_ERROR; snprintf(tab->request.message,sizeof(tab->request.message),"Query parameters exceed URL limit."); return; }
    if (!Request_ValidateURL(effectiveUrl, error, sizeof(error)))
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
    item->job = HttpAsync_StartWithTimeout(tab->request.method, effectiveUrl, tab->body.text,
                                          tab->headers.text, tab->timeout_ms);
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
    tab->timeout_ms = 30000L;
    UI_TextInputInit(&tab->url);
    BodyEditor_Init(&tab->body);
    BodyEditor_Init(&tab->headers);
    BodyEditor_Init(&tab->params);
    tab->params.placeholder = "page=2\nsearch=hello world";
    tab->headers.placeholder = "Accept: application/json";
    Request_Init(&tab->request);
    tab->number = nextTabNumber++;
}
static void Initialize(void)
{
    UI_ButtonInit(&methodButton, "GET", theme.input, theme.success);
    UI_ButtonInit(&sendButton, "Send", theme.accent, theme.text);
    InitializeTab(&tabs[0]);
    UI_TextInputInit(&saveName); UI_TextInputInit(&collectionName); UI_TextInputInit(&renameInput); Store_Load();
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
    JsonFormatter_Free(tab->formattedResponse);
    tab->formattedResponse = NULL;
    HttpClient_FreeResponse(&tab->response);
    tab->request.status = REQUEST_IDLE;
    tab->request.message[0] = '\0';
    tab->bodyError = false;
    tab->bodyMessage[0] = '\0';
    tab->responseScroll = 0;
    tab->copiedUntil = 0.0;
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
    tab->params.focused = false;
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
    JsonFormatter_Free(tabs[index].formattedResponse);
    tabs[index].formattedResponse = NULL;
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
DrawSemiboldText("API FORGE", 20, 18, 26, theme.text);
    DrawRegularText("Desktop API Testing Platform", 265, 25, 16, theme.muted);
    DrawRegularText("v1.0", width - 75, 24, 16, theme.muted);
    DrawLine(0, 64, width, 64, theme.border);
}
static void LoadStored(const StoredRequest *saved) {
    if (!saved) return;
    if (tabCount < MAX_REQUEST_TABS) AddTab();
    RequestTab *tab=GetActiveTab(); ClearResult(tab);
    Request_SetMethod(&tab->request,saved->method);
    Request_SetURL(&tab->request,saved->url);
    snprintf(tab->url.text,sizeof(tab->url.text),"%s",saved->url);
    tab->url.length=(int)strlen(tab->url.text);tab->url.cursor=tab->url.length;
    BodyEditor *eds[]={&tab->body,&tab->headers,&tab->params};
    const char *texts[]={saved->body,saved->headers,saved->params};
    for(int i=0;i<3;i++){snprintf(eds[i]->text,sizeof(eds[i]->text),"%s",texts[i]);eds[i]->length=(int)strlen(eds[i]->text);eds[i]->cursor=eds[i]->length;eds[i]->anchor=eds[i]->cursor;}
}
/* Small native vector icons. No font glyphs or external image assets needed. */
typedef enum { ICON_PLUS, ICON_SAVE, ICON_FOLDER, ICON_FILE, ICON_CLOCK,
               ICON_PENCIL, ICON_TRASH, ICON_SEND, ICON_CLOSE, ICON_CHECK } ForgeIcon;

static void ForgeDrawIcon(ForgeIcon kind, int x, int y, Color c)
{
    float a = (float)x, b = (float)y;
    switch (kind) {
    case ICON_PLUS:
        DrawLineEx((Vector2){a+7,b+2},(Vector2){a+7,b+12},2,c);
        DrawLineEx((Vector2){a+2,b+7},(Vector2){a+12,b+7},2,c);
        break;
    case ICON_SAVE:
        DrawRectangleLinesEx((Rectangle){a+1,b+1,13,13},1.5f,c);
        DrawRectangleRec((Rectangle){a+4,b+1,7,5},c);
        DrawRectangleLinesEx((Rectangle){a+4,b+9,7,5},1,c);
        break;
    case ICON_FOLDER:
        DrawLineEx((Vector2){a+1,b+4},(Vector2){a+5,b+4},1.6f,c);
        DrawLineEx((Vector2){a+5,b+4},(Vector2){a+7,b+6},1.6f,c);
        DrawRectangleLinesEx((Rectangle){a+1,b+6,13,8},1.5f,c);
        break;
    case ICON_FILE:
        DrawRectangleLinesEx((Rectangle){a+2,b+1,10,13},1.5f,c);
        DrawLineEx((Vector2){a+4,b+6},(Vector2){a+10,b+6},1,c);
        DrawLineEx((Vector2){a+4,b+9},(Vector2){a+9,b+9},1,c);
        break;
    case ICON_CLOCK:
        DrawCircleLines(x+7,y+7,6,c);
        DrawLineEx((Vector2){a+7,b+7},(Vector2){a+7,b+3},1.5f,c);
        DrawLineEx((Vector2){a+7,b+7},(Vector2){a+10,b+9},1.5f,c);
        break;
    case ICON_PENCIL:
        DrawLineEx((Vector2){a+3,b+11},(Vector2){a+11,b+3},3,c);
        DrawLineEx((Vector2){a+2,b+13},(Vector2){a+5,b+12},1.5f,c);
        break;
    case ICON_TRASH:
        DrawRectangleLinesEx((Rectangle){a+4,b+5,7,9},1.5f,c);
        DrawLineEx((Vector2){a+2,b+4},(Vector2){a+13,b+4},1.5f,c);
        DrawLineEx((Vector2){a+6,b+2},(Vector2){a+9,b+2},1.5f,c);
        break;
    case ICON_SEND:
        DrawLineEx((Vector2){a+1,b+2},(Vector2){a+14,b+7},1.5f,c);
        DrawLineEx((Vector2){a+14,b+7},(Vector2){a+1,b+13},1.5f,c);
        DrawLineEx((Vector2){a+1,b+13},(Vector2){a+4,b+8},1.5f,c);
        DrawLineEx((Vector2){a+4,b+8},(Vector2){a+14,b+7},1.5f,c);
        break;
    case ICON_CLOSE:
        DrawLineEx((Vector2){a+3,b+3},(Vector2){a+11,b+11},1.8f,c);
        DrawLineEx((Vector2){a+11,b+3},(Vector2){a+3,b+11},1.8f,c);
        break;
    case ICON_CHECK:
        DrawLineEx((Vector2){a+2,b+7},(Vector2){a+6,b+11},2,c);
        DrawLineEx((Vector2){a+6,b+11},(Vector2){a+13,b+3},2,c);
        break;
    }
}

/* Sidebar rows are clipped to avoid overflowing long request names. */
static void SidebarRowText(const char *label, int y, Color color, ForgeIcon icon, Color iconColor)
{
    char clipped[96];
    snprintf(clipped, sizeof(clipped), "%s", label);
    while (clipped[0] && MeasureTextEx(Fonts_Get()->regular, clipped, 13, 1).x > 168)
        clipped[strlen(clipped) - 1] = '\0';
    ForgeDrawIcon(icon, 19, y + 5, iconColor);
    DrawRegularText(clipped, 40, y + 5, 13, color);
}

static bool SidebarRightClicked(Rectangle r, Rectangle viewport)
{
    Vector2 mouse = GetMousePosition();
    return IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) &&
           CheckCollisionPointRec(mouse, r) && CheckCollisionPointRec(mouse, viewport);
}

static void OpenContextMenu(int kind, int index, int height)
{
    Vector2 mouse = GetMousePosition();
    contextKind = kind;
    contextIndex = index;
    contextX = (int)mouse.x;
    if (contextX > 110) contextX = 110;
    if (contextX < 8) contextX = 8;
    contextY = (int)mouse.y;
    if (contextY > height - 120) contextY = height - 120;
    if (contextY < 70) contextY = 70;
}

static void StartContextAction(int action)
{
    actionKind = contextKind;
    actionIndex = contextIndex;
    contextAction = action;
    contextKind = 0;
    if (action == 1) {
        const char *name = actionKind == 1 ? collections[actionIndex] : savedRequests[actionIndex].name;
        snprintf(renameInput.text, sizeof(renameInput.text), "%s", name);
        renameInput.length = (int)strlen(renameInput.text);
        renameInput.cursor = renameInput.length;
        renameInput.focused = true;
        saveName.focused = false;
        collectionName.focused = false;
    }
}

static void DrawSidebar(int height)
{
    const int left = 12, wide = 214;
    const int listTop = 425;
    const int listBottom = height - 84;
    DrawRectangle(0, 65, 240, height - 95, theme.surface);
    DrawSemiboldText("WORKSPACE", 15, 78, 14, theme.muted);

    Rectangle add = {left, 103, wide, 31};
    DrawRectangleRec(add, theme.input);
    ForgeDrawIcon(ICON_PLUS, 21, 111, theme.text);
    DrawRegularText("New Request", 43, 110, 14, theme.text);
    if (Clicked(add) && contextAction == 0) AddTab();

    DrawRegularText("SAVE REQUEST", 15, 146, 12, theme.muted);
    Rectangle nameBounds = {left, 165, wide, 31};
    if (!contextAction) UI_TextInputUpdate(&saveName, nameBounds);
    UI_TextInputDraw(&saveName, "My Request");
    Rectangle save = {left, 203, wide, 30};
    DrawRectangleRec(save, theme.accent);
    ForgeDrawIcon(ICON_SAVE, 21, 210, theme.text);
    DrawRegularText("Save Current Request", 43, 210, 13, theme.text);
    if (Clicked(save) && contextAction == 0) {
        RequestTab *tab = GetActiveTab();
        StoredRequest item = {0};
        snprintf(item.name, sizeof(item.name), "%.79s", saveName.text[0] ? saveName.text : "Untitled");
        if (selectedCollection >= 0 && selectedCollection < collectionCount)
            snprintf(item.collection, sizeof(item.collection), "%s", collections[selectedCollection]);
        item.method = tab->request.method;
        snprintf(item.url, sizeof(item.url), "%s", tab->request.url);
        snprintf(item.body, sizeof(item.body), "%s", tab->body.text);
        snprintf(item.headers, sizeof(item.headers), "%s", tab->headers.text);
        snprintf(item.params, sizeof(item.params), "%s", tab->params.text);
        snprintf(uiNotice, sizeof(uiNotice), "%s", Store_Add(&item) ? "Request saved" : "Save failed or full");
    }

    DrawRegularText("CREATE COLLECTION", 15, 246, 12, theme.muted);
    Rectangle collBounds = {left, 264, wide, 31};
    if (!contextAction) UI_TextInputUpdate(&collectionName, collBounds);
    UI_TextInputDraw(&collectionName, "Collection name");
    Rectangle make = {left, 302, wide, 28};
    DrawRectangleRec(make, theme.input);
    ForgeDrawIcon(ICON_FOLDER, 21, 308, theme.text);
    DrawRegularText("Create Collection", 43, 308, 13, theme.text);
    if (Clicked(make) && contextAction == 0)
        snprintf(uiNotice, sizeof(uiNotice), "%s", Store_AddCollection(collectionName.text)
                 ? "Collection created" : "Collection name invalid/full");

    /* AF-030: portable JSON backup in the current working directory. */
    Rectangle exportButton = {left, 340, 103, 30};
    Rectangle importButton = {left + 111, 340, 103, 30};
    bool exportHover = CheckCollisionPointRec(GetMousePosition(), exportButton);
    bool importHover = CheckCollisionPointRec(GetMousePosition(), importButton);
    DrawRectangleRounded(exportButton, 0.2f, 6, exportHover ? theme.accent : theme.input);
    DrawRectangleRounded(importButton, 0.2f, 6, importHover ? theme.accent : theme.input);
    DrawSemiboldText("Export JSON", left + 9, 348, 12, theme.text);
    DrawSemiboldText("Import JSON", left + 120, 348, 12, theme.text);
    if (exportHover || importHover) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
    if (contextAction == 0 && contextKind == 0 && Clicked(exportButton)) {
        bool exported = Store_ExportJSON("api-forge-collections.json") != 0;
        ShowTransferNotice(exported,
                           exported ? "Collections saved to api-forge-collections.json"
                                    : "Could not export collections. Check file permissions.");
    }
    if (contextAction == 0 && contextKind == 0 && Clicked(importButton)) {
        int imported = Store_ImportJSON("api-forge-collections.json");
        if (imported) {
            selectedCollection = -1;
            sidebarScroll = 0;
        }
        ShowTransferNotice(imported != 0,
                           imported ? "Collections imported successfully."
                                    : "Import failed: file missing, invalid, or storage full.");
    }
    DrawRegularText("File: api-forge-collections.json", left, 382, 10, theme.muted);

    if (listBottom > listTop) {
        int visibleSaved = 0;
        for (int i = 0; i < savedCount; i++)
            if (selectedCollection < 0 ||
                (selectedCollection < collectionCount &&
                 strcmp(savedRequests[i].collection, collections[selectedCollection]) == 0))
                visibleSaved++;
        int contentHeight = 27 + 28 + collectionCount * 28 + 14 + 25 +
                            visibleSaved * 28 + 14 + 25 + historyCount * 28 + 14;
        int maxScroll = contentHeight - (listBottom - listTop);
        if (maxScroll < 0) maxScroll = 0;
        Rectangle viewport = {0, (float)listTop, 240, (float)(listBottom - listTop)};
        if (CheckCollisionPointRec(GetMousePosition(), viewport) && !contextAction && !contextKind)
            sidebarScroll -= (int)(GetMouseWheelMove() * 36.0f);
        if (sidebarScroll < 0) sidebarScroll = 0;
        if (sidebarScroll > maxScroll) sidebarScroll = maxScroll;

        BeginScissorMode(8, listTop, 220, listBottom - listTop);
        int y = listTop + 4 - sidebarScroll;
        DrawSemiboldText("COLLECTIONS", 15, y, 13, theme.muted);
        y += 27;
        Rectangle all = {left, (float)y, wide, 25};
        DrawRectangleRec(all, selectedCollection == -1 ? theme.accent : theme.input);
        SidebarRowText("All saved requests", y, theme.text, ICON_FOLDER, theme.text);
        if (!contextAction && !contextKind && Clicked(all) && CheckCollisionPointRec(GetMousePosition(), viewport))
            selectedCollection = -1;
        y += 28;
        for (int i = 0; i < collectionCount; i++, y += 28) {
            Rectangle r = {left, (float)y, wide, 25};
            DrawRectangleRec(r, selectedCollection == i ? theme.accent : theme.surface);
            SidebarRowText(collections[i], y, theme.text, ICON_FOLDER, (Color){251,191,36,255});
            if (!contextAction && SidebarRightClicked(r, viewport)) OpenContextMenu(1, i, height);
            else if (!contextAction && !contextKind && Clicked(r) && CheckCollisionPointRec(GetMousePosition(), viewport))
                selectedCollection = i;
        }
        y += 14;
        DrawSemiboldText("SAVED REQUESTS", 15, y, 13, theme.muted);
        y += 25;
        for (int i = savedCount - 1; i >= 0; i--) {
            if (selectedCollection >= 0 && selectedCollection < collectionCount &&
                strcmp(savedRequests[i].collection, collections[selectedCollection]) != 0) continue;
            Rectangle r = {left, (float)y, wide, 25};
            if (CheckCollisionPointRec(GetMousePosition(), r)) DrawRectangleRec(r, theme.input);
            SidebarRowText(savedRequests[i].name, y, theme.text, ICON_FILE, theme.success);
            if (!contextAction && SidebarRightClicked(r, viewport)) OpenContextMenu(2, i, height);
            else if (!contextAction && !contextKind && Clicked(r) && CheckCollisionPointRec(GetMousePosition(), viewport))
                LoadStored(&savedRequests[i]);
            y += 28;
        }
        y += 14;
        DrawSemiboldText("HISTORY", 15, y, 13, theme.muted);
        y += 25;
        for (int i = 0; i < historyCount; i++, y += 28) {
            char label[120];
            snprintf(label, sizeof(label), "%s %ld %.65s", Request_MethodName(history[i].method),
                     history[i].status, history[i].url);
            Rectangle r = {left, (float)y, wide, 25};
            if (CheckCollisionPointRec(GetMousePosition(), r)) DrawRectangleRec(r, theme.input);
            SidebarRowText(label, y, theme.text, ICON_CLOCK, theme.muted);
            if (!contextAction && !contextKind && Clicked(r) && CheckCollisionPointRec(GetMousePosition(), viewport)) {
                if (tabCount < MAX_REQUEST_TABS) AddTab();
                RequestTab *t = GetActiveTab();
                ClearResult(t);
                Request_SetMethod(&t->request, history[i].method);
                Request_SetURL(&t->request, history[i].url);
                snprintf(t->url.text, sizeof(t->url.text), "%s", history[i].url);
                t->url.length = (int)strlen(t->url.text);
                t->url.cursor = t->url.length;
            }
        }
        EndScissorMode();
    }

    DrawRectangle(0, height - 83, 240, 52, theme.surface);
    DrawLine(12, height - 83, 226, height - 83, theme.border);
    BeginScissorMode(12, height - 70, 215, 26);
    DrawRegularText(uiNotice, 15, height - 65, 12, theme.muted);
    EndScissorMode();
    DrawLine(239, 65, 239, height - 30, theme.border);

    /* Draw context menu after the scroll clipping has ended. */
    if (contextKind != 0 && contextAction == 0) {
        Rectangle menu = {(float)contextX, (float)contextY, 122, 62};
        Rectangle rename = {(float)contextX + 2, (float)contextY + 2, 118, 28};
        Rectangle del = {(float)contextX + 2, (float)contextY + 32, 118, 28};
        DrawRectangleRec(menu, theme.background);
        DrawRectangleLinesEx(menu, 1, theme.border);
        DrawRectangleRec(rename, CheckCollisionPointRec(GetMousePosition(), rename) ? theme.input : theme.background);
        DrawRectangleRec(del, CheckCollisionPointRec(GetMousePosition(), del) ? theme.input : theme.background);
        ForgeDrawIcon(ICON_PENCIL, contextX + 9, contextY + 8, theme.muted);
        DrawRegularText("Rename", contextX + 32, contextY + 8, 14, theme.text);
        ForgeDrawIcon(ICON_TRASH, contextX + 9, contextY + 38, errorColor);
        DrawRegularText("Delete", contextX + 32, contextY + 38, 14, errorColor);
        if (IsKeyPressed(KEY_ESCAPE)) contextKind = 0;
        else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(GetMousePosition(), rename)) StartContextAction(1);
            else if (CheckCollisionPointRec(GetMousePosition(), del)) StartContextAction(2);
            else contextKind = 0;
        }
    }

    /* Modal overlay: keeps destructive actions from happening accidentally. */
    if (contextAction != 0) {
        const int px = 12, py = 366;
        DrawRectangle(7, py - 10, 225, 138, theme.background);
        DrawRectangleLines(7, py - 10, 225, 138, theme.border);
        DrawSemiboldText(contextAction == 1 ? "RENAME" : "DELETE CONFIRMATION", px, py, 13, theme.text);
        if (contextAction == 1) {
            Rectangle field = {px, (float)(py + 24), 214, 30};
            UI_TextInputUpdate(&renameInput, field);
            UI_TextInputDraw(&renameInput, "New name");
        } else {
            DrawRegularText("Delete this item?", px, py + 27, 13, theme.muted);
        }
        Rectangle cancel = {px, (float)(py + 70), 99, 30};
        Rectangle confirm = {px + 106, (float)(py + 70), 108, 30};
        DrawRectangleRec(cancel, theme.input);
        DrawRectangleRec(confirm, contextAction == 2 ? errorColor : theme.accent);
        ForgeDrawIcon(ICON_CLOSE, px + 10, py + 78, theme.text);
        DrawRegularText("Cancel", px + 30, py + 78, 13, theme.text);
        ForgeDrawIcon(contextAction == 1 ? ICON_CHECK : ICON_TRASH, px + 115, py + 78, theme.text);
        DrawRegularText(contextAction == 1 ? "Save" : "Delete", px + 136, py + 78, 13, theme.text);
        if (IsKeyPressed(KEY_ESCAPE) || Clicked(cancel)) {
            contextAction = 0;
            renameInput.focused = false;
        } else if (Clicked(confirm) || (contextAction == 1 && IsKeyPressed(KEY_ENTER))) {
            int ok = 0;
            if (actionKind == 1) {
                if (contextAction == 1) ok = Store_RenameCollection(actionIndex, renameInput.text);
                else {
                    ok = Store_DeleteCollection(actionIndex);
                    if (ok) {
                        if (selectedCollection == actionIndex) selectedCollection = -1;
                        else if (selectedCollection > actionIndex) selectedCollection--;
                    }
                }
            } else if (actionKind == 2) {
                if (contextAction == 1) ok = Store_RenameRequest(actionIndex, renameInput.text);
                else ok = Store_DeleteRequest(actionIndex);
            }
            snprintf(uiNotice, sizeof(uiNotice), "%s", ok ? "Change saved" : "Operation failed (check name/storage)");
            if (ok) { contextAction = 0; renameInput.focused = false; }
        }
    }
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
    if ((tab->request.method == HTTP_METHOD_POST || tab->request.method == HTTP_METHOD_PUT || tab->request.method == HTTP_METHOD_PATCH) &&
        !BodyEditor_CheckJSON(tab->body.text, tab->bodyMessage, (int)sizeof(tab->bodyMessage)))
    {
        tab->bodyError = true;
        tab->request.status = REQUEST_ERROR;
        snprintf(tab->request.message, sizeof(tab->request.message), "%s", tab->bodyMessage);
        return;
    }
    StartRequest(tab);
}

/* AF-029: Compact timeout selector in the request editor heading row. */
static void DrawTimeoutSelector(RequestTab *tab, int x, int y)
{
    static const long values[] = {5000L, 10000L, 30000L, 60000L};
    static const char *labels[] = {"5s", "10s", "30s", "60s"};
    DrawRegularText("Timeout", x, y + 7, 14, theme.muted);
    for (int i = 0; i < 4; ++i)
    {
        Rectangle button = {(float)(x + 80 + i * 57), (float)y, 52.0f, 30.0f};
        bool selected = tab->timeout_ms == values[i];
        bool hovered = CheckCollisionPointRec(GetMousePosition(), button);
        Color background = selected ? theme.accent : hovered ? theme.input : theme.surface;
        DrawRectangleRounded(button, 0.25f, 8, background);
        DrawRectangleRoundedLinesEx(button, 0.25f, 8, 1.0f,
                                    selected ? theme.accent : theme.border);
        DrawSemiboldText(labels[i], (int)button.x + 14, (int)button.y + 6, 14, theme.text);
        if (hovered) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
        if (Clicked(button)) tab->timeout_ms = values[i];
    }
}

static void DrawRequestEditor(int width)
{
    RequestTab *tab = GetActiveTab();
    const int x = 270, contentWidth = width - 300;
    DrawSemiboldText("Request Editor", x, 119, 19, theme.text);
    /* Keep controls from overlapping the title in narrower windows. */
    if (width >= 850) DrawTimeoutSelector(tab, x + 230, 115);
    Rectangle method = {(float)x, 154, 100, 44};
    Rectangle url = {(float)(x + 110), 154, (float)(contentWidth - 250), 44};
    Rectangle send = {(float)(width - 170), 154, 140, 44};
    methodButton.label = Request_MethodName(tab->request.method);
    if (UI_ButtonUpdate(&methodButton, method))
    {
        Request_SetMethod(&tab->request, (HttpMethod)((tab->request.method + 1) % 5));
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
    ForgeDrawIcon(tab->request.status == REQUEST_LOADING ? ICON_CLOSE : ICON_SEND, width - 151, 168, theme.text);
}
static void DrawBodyEditor(int width)
{
    RequestTab *tab=GetActiveTab();const int x=270;
    const char *names[]={"Body","Headers","Params"};
    for(int i=0;i<3;i++){
        Rectangle r={(float)(x+i*115),213,108,32};
        if(Clicked(r)){tab->editorMode=i;tab->body.focused=false;tab->headers.focused=false;tab->params.focused=false;}
        DrawRectangleRec(r,tab->editorMode==i?theme.input:theme.surface);
        DrawSemiboldText(names[i],x+12+i*115,219,17,theme.text);
    }
    DrawRegularText(tab->editorMode==1?"Name: Value per line":tab->editorMode==2?"One key=value per line":tab->request.method==HTTP_METHOD_GET?"GET sends no body":"JSON request body",x+355,222,13,theme.muted);
    Rectangle bounds={(float)x,250,(float)(width-300),150};
    BodyEditor *eds[]={&tab->body,&tab->headers,&tab->params};BodyEditor *editor=eds[tab->editorMode];
    char old[BODY_CAPACITY];memcpy(old,editor->text,sizeof(old));
    BodyEditor_Update(editor,bounds);if(strcmp(old,editor->text)!=0)ClearResult(tab);BodyEditor_Draw(editor);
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
    /* AF-028: Interactive copy button with per-tab confirmation. */
    if (tab->request.status == REQUEST_COMPLETED && panelWidth >= 220)
    {
        Rectangle copyButton = {(float)(x + panelWidth - 145), 418.0f, 145.0f, 32.0f};
        bool hovered = CheckCollisionPointRec(GetMousePosition(), copyButton);
        bool pressed = hovered && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
        bool copied = GetTime() < tab->copiedUntil;
        Color buttonColor = copied ? (Color){22, 163, 74, 255}
                            : pressed ? (Color){29, 78, 216, 255}
                            : hovered ? (Color){59, 130, 246, 255}
                                      : theme.accent;

        DrawRectangleRounded(copyButton, 0.25f, 8, buttonColor);
        DrawRectangleRoundedLinesEx(copyButton, 0.25f, 8, 1.0f,
                                    hovered ? theme.text : theme.border);

        if (copied)
        {
            ForgeDrawIcon(ICON_CHECK, (int)copyButton.x + 16,
                          (int)copyButton.y + 9, theme.text);
        }
        else
        {
            int iconX = (int)copyButton.x + 16;
            int iconY = (int)copyButton.y + 8;
            DrawRectangleLines(iconX + 2, iconY + 3, 12, 13, theme.text);
            DrawRectangle(iconX + 5, iconY, 6, 5, theme.text);
        }

        DrawSemiboldText(copied ? "Copied!" : "Copy Body",
                         (int)copyButton.x + 42,
                         (int)copyButton.y + 7, 14, theme.text);

        if (hovered)
        {
            SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
        }
        if (Clicked(copyButton))
        {
            SetClipboardText(tab->response.body ? tab->response.body : "");
            tab->copiedUntil = GetTime() + 1.5;
        }
    }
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
    const char *bodyText = tab->formattedResponse != NULL
                               ? tab->formattedResponse
                               : (tab->response.body ? tab->response.body : "");
    const char *headers = tab->response.headers ? tab->response.headers : "";
    const int headerHeight = 78, lineHeight = 23, innerX = x + 20,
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
snprintf(statusLabel, sizeof(statusLabel), "HTTP %ld %s",
         tab->response.status_code,
         HttpStatus_Reason(tab->response.status_code));

DrawSemiboldText(
    statusLabel,
    innerX,
    y + 12,
    20,
    !HttpStatus_IsSuccess(tab->response.status_code)
        ? errorColor
        : theme.success
);

/* AF-026: Response time and body size */
char metricsLabel[128];

double responseTime = tab->response.response_time_ms;
size_t responseSize = tab->response.body_size;

if (responseSize >= 1024 * 1024)
{
    snprintf(metricsLabel, sizeof(metricsLabel),
             "Time: %.0f ms  |  Size: %.2f MB",
             responseTime,
             (double)responseSize / (1024.0 * 1024.0));
}
else if (responseSize >= 1024)
{
    snprintf(metricsLabel, sizeof(metricsLabel),
             "Time: %.0f ms  |  Size: %.2f KB",
             responseTime,
             (double)responseSize / 1024.0);
}
else
{
    snprintf(metricsLabel, sizeof(metricsLabel),
             "Time: %.0f ms  |  Size: %zu B",
             responseTime,
             responseSize);
}

DrawRegularText(metricsLabel, innerX, y + 43, 14, theme.muted);

DrawRegularText(
    "LIVE RESPONSE",
    x + panelWidth - 175,
    y + 20,
    13,
    theme.muted
);

DrawLine(
    innerX,
    y + headerHeight - 1,
    x + panelWidth - 20,
    y + headerHeight - 1,
    theme.border
);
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
/* Draw above the workspace so the message cannot be hidden by other panels. */
static void DrawTransferNotice(int width, int height)
{
    if (transferNoticeUntil <= GetTime() || width < 500 || height < 210)
        return;

    const float panelWidth = width >= 760 ? 420.0f : (float)(width - 40);
    const Rectangle panel = {(float)width - panelWidth - 20.0f, 76.0f,
                             panelWidth, 90.0f};
    const Color background = transferNoticeSuccess
                                 ? (Color){17, 67, 48, 255}
                                 : (Color){91, 31, 43, 255};
    const Color accent = transferNoticeSuccess
                             ? (Color){74, 222, 128, 255}
                             : (Color){248, 113, 113, 255};

    DrawRectangleRounded(panel, 0.16f, 8, background);
    DrawRectangleRoundedLinesEx(panel, 0.16f, 8, 2.0f, accent);
    /* Status symbol: checkmark for success, X for failure. */
    const int iconX = (int)panel.x + 18;
    const int iconY = (int)panel.y + 18;
    DrawCircleLines(iconX + 10, iconY + 10, 11.0f, accent);
    if (transferNoticeSuccess) {
        DrawLineEx((Vector2){iconX + 4, iconY + 10},
                   (Vector2){iconX + 9, iconY + 15}, 2.5f, accent);
        DrawLineEx((Vector2){iconX + 9, iconY + 15},
                   (Vector2){iconX + 17, iconY + 5}, 2.5f, accent);
    } else {
        DrawLineEx((Vector2){iconX + 5, iconY + 5},
                   (Vector2){iconX + 15, iconY + 15}, 2.5f, accent);
        DrawLineEx((Vector2){iconX + 15, iconY + 5},
                   (Vector2){iconX + 5, iconY + 15}, 2.5f, accent);
    }

    DrawSemiboldText(transferNoticeSuccess ? "JSON Operation Successful"
                                           : "JSON Operation Failed",
                     (int)panel.x + 51, (int)panel.y + 13, 19, accent);
    /* Clip lengthy details to the notification rather than spilling out. */
    BeginScissorMode((int)panel.x + 17, (int)panel.y + 47,
                     (int)panel.width - 34, 30);
    DrawRegularText(transferNotice, (int)panel.x + 18,
                    (int)panel.y + 50, 14, theme.text);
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
        status = "API Forge | Sending request...";
    }
    else if (tab->request.status == REQUEST_COMPLETED)
    {
        status = "API Forge | Live request completed";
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
    SetMouseCursor(MOUSE_CURSOR_DEFAULT);
    ClearBackground(theme.background);
    DrawHeader(width);
    DrawSidebar(height);
    DrawTabs(width);
    DrawRequestEditor(width);
    DrawBodyEditor(width);
    DrawResponseViewer(width, height);
    DrawStatusBar(width, height);
    DrawTransferNotice(width, height);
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
        JsonFormatter_Free(tabs[i].formattedResponse);
        tabs[i].formattedResponse = NULL;
        HttpClient_FreeResponse(&tabs[i].response);
    }
}
