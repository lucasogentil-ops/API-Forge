#include "ui.h"
#include "fonts.h"
#include "request.h"
#include "body_editor.h"
#include "http_async.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define MAX_REQUEST_TABS 8
#define TAB_WIDTH 138

static const UITheme theme = {
    .background={15,23,42,255}, .surface={30,41,59,255},
    .input={51,65,85,255}, .accent={37,99,235,255},
    .text={241,245,249,255}, .muted={148,163,184,255},
    .border={71,85,105,255}, .success={74,222,128,255}
};
static const Color errorColor={248,113,113,255};

/* Every tab owns its own input, editor, validation, and scroll state. */
typedef struct {
    UITextInput url;
    BodyEditor body;
    RequestState request;
    bool bodyError;
    char bodyMessage[256];
    int responseScroll;
    int number;
    unsigned generation;
    HttpResponse response;
} RequestTab;

static RequestTab tabs[MAX_REQUEST_TABS];
static int tabCount=0, activeTab=0, nextTabNumber=1;
static bool initialized=false;
static UIButton methodButton, sendButton;

typedef struct PendingGet {
    HttpAsyncJob *job;
    int tabNumber;
    unsigned generation;
    struct PendingGet *next;
} PendingGet;

static PendingGet *pendingGets = NULL;

static void PollRequests(void)
{
    PendingGet **link = &pendingGets;
    while (*link) {
        PendingGet *item = *link;
        HttpResponse response = {0};
        bool success = false;
        if (!HttpAsync_TakeResult(item->job, &response, &success)) {
            link = &item->next;
            continue;
        }
        for (int i = 0; i < tabCount; i++) {
            RequestTab *tab = &tabs[i];
            if (tab->number == item->tabNumber &&
                tab->generation == item->generation &&
                tab->request.status == REQUEST_LOADING) {
                tab->response = response;
                memset(&response, 0, sizeof(response));
                tab->request.status = success ? REQUEST_COMPLETED : REQUEST_ERROR;
                snprintf(tab->request.message, sizeof(tab->request.message),
                    "%s", success ? "Request completed." :
                    (tab->response.error_message ? tab->response.error_message : "Network request failed."));
                break;
            }
        }
        HttpClient_FreeResponse(&response);
        *link = item->next;
        free(item);
    }
}

static void StartGet(RequestTab *tab)
{
    char error[REQUEST_MESSAGE_CAPACITY];
    if (!Request_ValidateURL(tab->request.url, error, sizeof(error))) {
        tab->request.status = REQUEST_ERROR;
        snprintf(tab->request.message, sizeof(tab->request.message), "%s", error);
        return;
    }
    PendingGet *item = calloc(1, sizeof(*item));
    if (item == NULL) {
        tab->request.status = REQUEST_ERROR;
        snprintf(tab->request.message, sizeof(tab->request.message), "Out of memory.");
        return;
    }
    item->job = HttpAsync_StartGet(tab->request.url);
    if (item->job == NULL) {
        free(item);
        tab->request.status = REQUEST_ERROR;
        snprintf(tab->request.message, sizeof(tab->request.message), "Could not start HTTP request.");
        return;
    }
    item->tabNumber = tab->number;
    item->generation = tab->generation;
    item->next = pendingGets;
    pendingGets = item;
    tab->request.status = REQUEST_LOADING;
    snprintf(tab->request.message, sizeof(tab->request.message), "Sending GET request...");
}

static void Text(Font font,const char *s,int x,int y,float size,Color color)
{
    Fonts_DrawText(font,s,(Vector2){(float)x,(float)y},size,color);
}
static void Regular(const char *s,int x,int y,float size,Color c)
{ Text(Fonts_Get()->regular,s,x,y,size,c); }
static void Semibold(const char *s,int x,int y,float size,Color c)
{ Text(Fonts_Get()->semibold,s,x,y,size,c); }
static void Mono(const char *s,int x,int y,float size,Color c)
{ Text(Fonts_Get()->mono,s,x,y,size,c); }

static void InitTab(RequestTab *tab)
{
    memset(tab,0,sizeof(*tab));
    UI_TextInputInit(&tab->url);
    BodyEditor_Init(&tab->body);
    Request_Init(&tab->request);
    tab->number=nextTabNumber++;
}
static void Initialize(void)
{
    UI_ButtonInit(&methodButton,"GET",theme.input,theme.success);
    UI_ButtonInit(&sendButton,"Send",theme.accent,theme.text);
    InitTab(&tabs[0]);
    tabCount=1;
    initialized=true;
}
static RequestTab *Current(void) { return &tabs[activeTab]; }
static void ClearResult(RequestTab *tab)
{
    tab->generation++;
    HttpClient_FreeResponse(&tab->response);
    tab->request.status=REQUEST_IDLE;
    tab->request.message[0]='\0';
    tab->bodyError=false;
    tab->bodyMessage[0]='\0';
    tab->responseScroll=0;
}
static void SwitchTab(int index)
{
    if(index<0 || index>=tabCount || index==activeTab) return;
    tabs[activeTab].url.focused=false;
    tabs[activeTab].body.focused=false;
    activeTab=index;
    tabs[activeTab].url.focused=false;
    tabs[activeTab].body.focused=false;
}
static void AddTab(void)
{
    if(tabCount>=MAX_REQUEST_TABS) return;
    tabs[activeTab].url.focused=false;
    tabs[activeTab].body.focused=false;
    InitTab(&tabs[tabCount]);
    activeTab=tabCount++;
}
static void CloseTab(int index)
{
    if(index<0 || index>=tabCount) return;
    HttpClient_FreeResponse(&tabs[index].response);
    if(tabCount==1) {
        /* Keep one empty tab so the workspace is always usable. */
        InitTab(&tabs[0]);
        activeTab=0;
        return;
    }
    for(int i=index;i<tabCount-1;i++) tabs[i]=tabs[i+1];
    tabCount--;
    if(activeTab>index) activeTab--;
    else if(activeTab==index && activeTab>=tabCount) activeTab=tabCount-1;
    tabs[activeTab].url.focused=false;
    tabs[activeTab].body.focused=false;
}
static bool Clicked(Rectangle r)
{
    return IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
           CheckCollisionPointRec(GetMousePosition(),r);
}
static void DrawHeader(int width)
{
    DrawRectangle(0,0,width,65,theme.surface);
    Semibold("API FORGE",24,18,26,theme.text);
    Regular("Desktop API Testing Platform",225,25,16,theme.muted);
    Regular("v0.1",width-75,24,16,theme.muted);
    DrawLine(0,64,width,64,theme.border);
}
static void DrawSidebar(int height)
{
    DrawRectangle(0,65,240,height-95,theme.surface);
    Semibold("WORKSPACE",20,95,17,theme.muted);
    Rectangle add={15,140,210,42};
    bool hover=CheckCollisionPointRec(GetMousePosition(),add);
    DrawRectangleRec(add,hover?theme.accent:theme.input);
    Regular("+ New Request",28,150,17,theme.text);
    if(Clicked(add)) AddTab();
    DrawLine(15,205,225,205,theme.border);
    Semibold("HISTORY",20,230,17,theme.muted);
    Regular("No requests yet",20,265,15,theme.muted);
    DrawLine(239,65,239,height-30,theme.border);
}
static void DrawTabs(int width)
{
    const int x0=270, y=77, h=34;
    const int available=width-x0-35;
    /* Fit tabs in the workspace, keeping the plus button visible. */
    int tabW=(available-39)/MAX_REQUEST_TABS;
    if(tabW>TAB_WIDTH) tabW=TAB_WIDTH;
    if(tabW<68) tabW=68;
    Vector2 mouse=GetMousePosition();
    bool pressed=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    int action=0, target=-1; /* 1 switch, 2 close, 3 add */
    for(int i=0;i<tabCount;i++) {
        int x=x0+i*tabW;
        Rectangle tab={(float)x,(float)y,(float)(tabW-3),(float)h};
        bool active=(i==activeTab);
        bool hover=CheckCollisionPointRec(mouse,tab);
        DrawRectangleRec(tab,active?theme.input:(hover?theme.surface:theme.background));
        DrawRectangleLinesEx(tab,1,active?theme.accent:theme.border);
        char label[48];
        snprintf(label,sizeof(label),"%s %d",Request_MethodName(tabs[i].request.method),tabs[i].number);
        BeginScissorMode(x+6,y+4,tabW-30,h-8);
        Mono(label,x+7,y+9,13,active?theme.text:theme.muted);
        EndScissorMode();
        Rectangle close={(float)(x+tabW-26),(float)(y+5),19,24};
        Regular("x",(int)close.x+5,y+9,14,theme.muted);
        if(pressed && CheckCollisionPointRec(mouse,close)) { action=2;target=i; }
        else if(pressed && hover && action==0) { action=1;target=i; }
    }
    int plusX=x0+tabCount*tabW;
    Rectangle plus={(float)plusX,(float)y,33,(float)h};
    DrawRectangleRec(plus,CheckCollisionPointRec(mouse,plus)?theme.accent:theme.input);
    DrawRectangleLinesEx(plus,1,theme.border);
    Semibold("+",plusX+10,y+4,22,theme.text);
    if(pressed && CheckCollisionPointRec(mouse,plus)) action=3;
    if(action==2) CloseTab(target);
    else if(action==1) SwitchTab(target);
    else if(action==3) AddTab();
}
static void DrawRequestEditor(int width)
{
    RequestTab *tab=Current();
    const int x=270, contentWidth=width-300;
    Semibold("Request Editor",x,119,19,theme.text);
    Rectangle method={(float)x,154,100,44};
    Rectangle url={(float)(x+110),154,(float)(contentWidth-250),44};
    Rectangle send={(float)(width-170),154,140,44};
    methodButton.label=Request_MethodName(tab->request.method);
    if(UI_ButtonUpdate(&methodButton,method)) {
        Request_SetMethod(&tab->request,tab->request.method==HTTP_METHOD_GET?HTTP_METHOD_POST:HTTP_METHOD_GET);
        ClearResult(tab);
        methodButton.label=Request_MethodName(tab->request.method);
    }
    UI_TextInputUpdate(&tab->url,url);
    if(strcmp(tab->request.url,tab->url.text)!=0) {
        Request_SetURL(&tab->request,tab->url.text);
        ClearResult(tab);
    }
    if(UI_ButtonUpdate(&sendButton,send)) {
        tab->bodyError=false;
        tab->bodyMessage[0]='\0';
        tab->responseScroll=0;
        ClearResult(tab);
        if (tab->request.method == HTTP_METHOD_GET) {
            StartGet(tab);
        } else if (Request_SendMock(&tab->request)) {
            if (!BodyEditor_CheckJSON(tab->body.text,tab->bodyMessage,(int)sizeof(tab->bodyMessage))) {
                tab->bodyError=true;
                tab->request.status=REQUEST_ERROR;
                snprintf(tab->request.message,sizeof(tab->request.message),"%s",tab->bodyMessage);
            }
        }
    }
    UI_ButtonDraw(&methodButton);
    UI_TextInputDraw(&tab->url,"Enter request URL...");
    UI_ButtonDraw(&sendButton);
}
static void DrawBodyEditor(int width)
{
    RequestTab *tab=Current();
    const int x=270;
    Semibold("Request Body",x,217,20,theme.text);
    if(tab->request.method==HTTP_METHOD_GET)
        Regular("GET requests do not use a body in this prototype",x+155,222,13,theme.muted);
    Rectangle bounds={(float)x,250,(float)(width-300),150};
    char old[BODY_CAPACITY];
    memcpy(old,tab->body.text,sizeof(old));
    BodyEditor_Update(&tab->body,bounds);
    if(strcmp(old,tab->body.text)!=0) ClearResult(tab);
    BodyEditor_Draw(&tab->body);
}
static int CountLines(const char *s)
{
    int count=1;
    for(;*s;s++) if(*s=='\n') count++;
    return count;
}
static void DrawLines(const char *s,int x,int y,int lineHeight,Color color)
{
    while(1) {
        const char *end=strchr(s,'\n');
        size_t n=end?(size_t)(end-s):strlen(s);
        char line[1024];
        if(n>=sizeof(line)) n=sizeof(line)-1;
        memcpy(line,s,n);line[n]='\0';
        Mono(line,x,y,15,color);
        if(!end) break;
        s=end+1;
        y+=lineHeight;
    }
}
static void DrawResponseViewer(int width,int height)
{
    RequestTab *tab=Current();
    const int x=270,w=width-300,y=455,h=height-y-55;
    Semibold("Response",x,425,20,theme.text);
    if(h<=2) return;
    DrawRectangle(x,y,w,h,theme.surface);
    DrawRectangleLines(x,y,w,h,theme.border);
    if(tab->request.status==REQUEST_IDLE) {
        BeginScissorMode(x+1,y+1,w-2,h-2);
        Mono("Response will appear here...",x+20,y+20,17,theme.muted);
        EndScissorMode();return;
    }
    if(tab->request.status==REQUEST_LOADING) {
        BeginScissorMode(x+1,y+1,w-2,h-2);
        Semibold("Sending GET request...",x+20,y+20,19,theme.muted);
        EndScissorMode();return;
    }
    if(tab->request.status==REQUEST_ERROR) {
        BeginScissorMode(x+1,y+1,w-2,h-2);
        Semibold(tab->bodyError?"JSON Body Error":
            (tab->response.error_message?"Network Error":"Validation Error"),x+20,y+20,19,errorColor);
        Regular(tab->request.message,x+20,y+55,16,theme.text);
        EndScissorMode();return;
    }
    bool post=tab->request.method==HTTP_METHOD_POST;
    const char *json=post
        ? "{\n  \"success\": true,\n  \"method\": \"POST\",\n  \"message\": \"Mock resource created\",\n  \"id\": 101,\n  \"status\": 201\n}"
        : "{\n  \"success\": true,\n  \"method\": \"GET\",\n  \"message\": \"Mock response generated\",\n  \"data\": {\n    \"id\": 1,\n    \"title\": \"API Forge sample\"\n  },\n  \"status\": 200\n}";
    bool real = tab->request.status == REQUEST_COMPLETED;
    if (real) json = tab->response.body ? tab->response.body : "";
    const int top=57,lineHeight=23,innerX=x+20,visible=h-top-12;
    int contentHeight=real ? (12+32+30+CountLines(json)*lineHeight+20) :
        (12+32+23+23+32+30+CountLines(json)*lineHeight+20);
    int maxScroll=contentHeight-visible;
    if(maxScroll<0) maxScroll=0;
    Rectangle panel={(float)x,(float)y,(float)w,(float)h};
    if(CheckCollisionPointRec(GetMousePosition(),panel))
        tab->responseScroll-=(int)(GetMouseWheelMove()*35.0f);
    if(tab->responseScroll<0) tab->responseScroll=0;
    if(tab->responseScroll>maxScroll) tab->responseScroll=maxScroll;
    BeginScissorMode(x+1,y+1,w-2,h-2);
    char statusLabel[64];
    if (real) snprintf(statusLabel,sizeof(statusLabel),"HTTP %ld",tab->response.status_code);
    else snprintf(statusLabel,sizeof(statusLabel),"%s",post?"201 Created":"200 OK");
    Semibold(statusLabel,innerX,y+15,20,
        real && tab->response.status_code >= 400 ? errorColor : theme.success);
    Regular(real?"LIVE RESPONSE":"MOCK RESPONSE",x+w-175,y+20,13,theme.muted);
    DrawLine(innerX,y+top-1,x+w-20,y+top-1,theme.border);
    EndScissorMode();
    if(visible<=0) return;
    BeginScissorMode(innerX,y+top,w-40,visible);
    int lineY=y+top+12-tab->responseScroll;
    if (!real) {
        Semibold("Headers",innerX,lineY,16,theme.text);lineY+=32;
        Mono("Content-Type: application/json",innerX,lineY,15,theme.muted);lineY+=23;
        Mono("X-API-Forge-Mock: true",innerX,lineY,15,theme.muted);lineY+=32;
    }
    Semibold("Body",innerX,lineY,16,theme.text);lineY+=30;
    DrawLines(json,innerX,lineY,lineHeight,theme.text);
    EndScissorMode();
}
static void DrawStatusBar(int width,int height)
{
    RequestTab *tab=Current();
    DrawRectangle(0,height-30,width,30,theme.surface);
    DrawLine(0,height-30,width,height-30,theme.border);
    const char *status="API Forge | Ready";
    Color color=theme.muted;
    if(tab->request.status==REQUEST_ERROR) {
        status=tab->bodyError?"API Forge | JSON body error":"API Forge | Invalid URL";
        color=errorColor;
    } else if(tab->request.status==REQUEST_LOADING) {
        status="API Forge | Sending GET request...";
    } else if(tab->request.status==REQUEST_COMPLETED) {
        status="API Forge | Live GET completed";
        color=theme.success;
    } else if(tab->request.status==REQUEST_VALIDATED) {
        status=tab->request.method==HTTP_METHOD_POST?"API Forge | Mock 201 Created":"API Forge | Mock 200 OK";
        color=theme.success;
    }
    Regular(status,20,height-23,14,color);
}
void UI_DrawWorkspace(int width,int height)
{
    if(!initialized) Initialize();
    PollRequests();
    ClearBackground(theme.background);
    DrawHeader(width);
    DrawSidebar(height);
    DrawTabs(width);
    DrawRequestEditor(width);
    DrawBodyEditor(width);
    DrawResponseViewer(width,height);
    DrawStatusBar(width,height);
}

void UI_Shutdown(void)
{
    while (pendingGets != NULL) {
        PendingGet *item = pendingGets;
        pendingGets = item->next;
        HttpAsync_Dispose(item->job);
        free(item);
    }
    for (int i = 0; i < tabCount; i++) {
        HttpClient_FreeResponse(&tabs[i].response);
    }
}
