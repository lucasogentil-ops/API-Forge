#include "http_client.h"
#include "http_async.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        if (!(x))                                                                                  \
        {                                                                                          \
            fprintf(stderr, "Failed: %s line %d\n", #x, __LINE__);                                 \
            failed = 1;                                                                            \
        }                                                                                          \
    } while (0)
int main(int argc, char **argv)
{
    if (argc != 5 || !HttpClient_Init())
    {
        return 2;
    }
    int failed = 0;
    HttpError expected = (HttpError)atoi(argv[2]);
    HttpRequest request = {.method = HTTP_METHOD_GET, .url = argv[1], .timeout_ms = 500};
    HttpResponse response = {0};
    int success = HttpClient_Send(&request, &response);
    CHECK(success == (expected == HTTP_ERROR_NONE));
    CHECK(response.error == expected);
    if (expected != HTTP_ERROR_NONE)
    {
        CHECK(response.error_message && strlen(response.error_message) > 10);
        if (expected != HTTP_ERROR_INVALID_REQUEST)
        {
            CHECK(response.transport_code != 0);
            CHECK(response.error_detail && response.error_detail[0]);
        }
        CHECK(response.body == NULL && response.body_size == 0);
        CHECK(strcmp(HttpClient_ErrorTitle(response.error), "No network error") != 0);
    }
    else
    {
        CHECK(response.status_code == 500);
        CHECK(response.body && strcmp(response.body, "server error") == 0);
        CHECK(response.headers != NULL);
        CHECK(response.error_message == NULL && response.error_detail == NULL);
    }
    HttpClient_FreeResponse(&response);
    CHECK(response.error == HTTP_ERROR_NONE && response.error_detail == NULL);
    HttpClient_FreeResponse(&response);
    /* Verify actual background failure propagation as used by the UI. */
    if (strcmp(argv[4], "refused") == 0)
    {
        HttpAsyncJob *job = HttpAsync_StartGet(argv[1]);
        CHECK(job != NULL);
        if (job)
        {
            bool ok = true;
            DWORD start = GetTickCount();
            while (!HttpAsync_TakeResult(job, &response, &ok))
            {
                if (GetTickCount() - start > 5000)
                {
                    HttpAsync_Dispose(job);
                    CHECK(0);
                    goto done;
                }
                Sleep(1);
            }
            CHECK(!ok && response.error == HTTP_ERROR_CONNECTION);
            CHECK(response.error_detail != NULL);
            HttpClient_FreeResponse(&response);
        }
    }
    request.url = argv[3];
    request.timeout_ms = 2000;
    CHECK(HttpClient_Send(&request, &response));
    CHECK(response.error == HTTP_ERROR_NONE && response.status_code == 200);
    CHECK(response.error_message == NULL && response.error_detail == NULL);
    CHECK(response.body && strcmp(response.body, "ok") == 0);
    HttpClient_FreeResponse(&response);
done:
    HttpClient_Shutdown();
    return failed;
}
