/* Include the workspace implementation to exercise its real tab lifecycle
 * without opening a window. No drawing or input functions are called. */
#include "../src/ui/ui.c"
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>

static int failed = 0;
#define CHECK(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        if (!(x))                                                                                  \
        {                                                                                          \
            fprintf(stderr, "Failed: %s line %d\n", #x, __LINE__);                                 \
            failed = 1;                                                                            \
        }                                                                                          \
    } while (0)

static int PendingCount(void)
{
    int count = 0;
    for (PendingRequest *item = pendingRequests; item; item = item->next)
    {
        count++;
    }
    return count;
}

static void SendTo(int index, const char *base, const char *path)
{
    char url[2048];
    snprintf(url, sizeof(url), "%s%s", base, path);
    ClearResult(&tabs[index]);
    Request_SetURL(&tabs[index].request, url);
    StartRequest(&tabs[index]);
}

static void DrainRequests(void)
{
    DWORD start = GetTickCount();
    while (pendingRequests && GetTickCount() - start < 6000)
    {
        PollRequests();
        Sleep(5);
    }
    CHECK(pendingRequests == NULL);
}

int main(int argc, char **argv)
{
    if (argc != 2 || !HttpClient_Init())
    {
        return 2;
    }
    Initialize();
    SendTo(0, argv[1], "/slow/first");
    StartRequest(&tabs[0]);
    CHECK(PendingCount() == 1); /* repeated send cannot create another worker */
    AddTab();
    SendTo(1, argv[1], "/fast/second");
    DWORD start = GetTickCount();
    while (tabs[1].request.status == REQUEST_LOADING && GetTickCount() - start < 1000)
    {
        PollRequests();
        Sleep(5);
    }
    CHECK(tabs[1].request.status == REQUEST_COMPLETED);
    CHECK(tabs[0].request.status == REQUEST_LOADING);
    DrainRequests();
    CHECK(tabs[0].response.body && strcmp(tabs[0].response.body, "/slow/first") == 0);
    CHECK(tabs[1].response.body && strcmp(tabs[1].response.body, "/fast/second") == 0);
    puts("PASS: concurrent tabs, out-of-order completion, duplicate-send guard");

    SendTo(0, argv[1], "/slow/obsolete");
    Sleep(50);
    SendTo(0, argv[1], "/fast/replacement");
    DrainRequests();
    CHECK(tabs[0].response.body && strcmp(tabs[0].response.body, "/fast/replacement") == 0);
    puts("PASS: edited tab and replacement cannot receive stale result");

    SendTo(0, argv[1], "/slow/closed");
    SendTo(1, argv[1], "/fast/survivor");
    CloseTab(0);
    DrainRequests();
    CHECK(tabCount == 1);
    CHECK(tabs[0].response.body && strcmp(tabs[0].response.body, "/fast/survivor") == 0);
    puts("PASS: close loading tab while remaining tab changes array index");

    SendTo(0, argv[1], "/slow/last-tab");
    int oldNumber = tabs[0].number;
    CloseTab(0);
    CHECK(tabCount == 1 && tabs[0].number != oldNumber);
    DrainRequests();
    CHECK(tabs[0].request.status == REQUEST_IDLE && tabs[0].response.body == NULL);
    puts("PASS: closing last loading tab creates a clean tab");

    SendTo(0, argv[1], "/slow/ui-cancel");
    CancelRequest(&tabs[0]);
    CHECK(tabs[0].request.status == REQUEST_CANCELLED);
    DrainRequests();
    CHECK(tabs[0].request.status == REQUEST_CANCELLED && tabs[0].response.body == NULL);

    char slowURL[2048];
    snprintf(slowURL, sizeof(slowURL), "%s/slow/cancel", argv[1]);
    HttpAsyncJob *job = HttpAsync_StartGet(slowURL);
    CHECK(job != NULL);
    if (job)
    {
        Sleep(50);
        HttpAsync_Cancel(job);
        HttpAsync_Cancel(job);
        HttpResponse result = {0};
        bool success = true;
        start = GetTickCount();
        while (!HttpAsync_TakeResult(job, &result, &success))
        {
            if (GetTickCount() - start > 5000)
            {
                CHECK(0);
                HttpAsync_Dispose(job);
                job = NULL;
                break;
            }
            Sleep(5);
        }
        if (job)
        {
            CHECK(!success && result.error == HTTP_ERROR_CANCELLED);
        }
        HttpClient_FreeResponse(&result);
    }
    HttpAsync_Cancel(NULL);
    HttpAsync_Dispose(NULL);
    puts("PASS: cooperative cancellation and safe repeated cancel");

    for (int i = 0; i < MAX_PENDING_REQUESTS; i++)
    {
        SendTo(0, argv[1], "/slow/bounded");
    }
    CHECK(PendingCount() == MAX_PENDING_REQUESTS);
    SendTo(0, argv[1], "/fast/over-limit");
    CHECK(PendingCount() == MAX_PENDING_REQUESTS && tabs[0].request.status == REQUEST_ERROR);
    DrainRequests();
    SendTo(0, argv[1], "/fast/after-limit");
    DrainRequests();
    CHECK(tabs[0].request.status == REQUEST_COMPLETED);
    puts("PASS: outstanding-job limit and recovery");

    while (tabCount < MAX_REQUEST_TABS)
    {
        AddTab();
    }
    AddTab();
    CHECK(tabCount == MAX_REQUEST_TABS);
    for (int i = 0; i < tabCount; i++)
    {
        SendTo(i, argv[1], "/slow/shutdown");
    }
    start = GetTickCount();
    UI_Shutdown();
    CHECK(pendingRequests == NULL && GetTickCount() - start < 5000);
    puts("PASS: eight-tab limit and shutdown with active workers");
    HttpClient_Shutdown();
    return failed;
}
