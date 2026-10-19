#include "http_client.h"
#include "http_async.h"
#include <windows.h>
#include <stdio.h>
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
    if (argc != 3 || !HttpClient_Init())
    {
        return 2;
    }
    int failed = 0;
    char error[256];
    const char *invalid[] = {"Missing colon",      ": empty-name", "Bad Name: x", " folded: x",
                             "X-Test: value\rbad", "X-Test: \001", "X-Test: \177"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
    {
        CHECK(!HttpClient_ValidateHeaders(invalid[i], error, sizeof(error)));
        CHECK(error[0] != '\0');
        HttpRequest bad = {.method = HTTP_METHOD_GET, .url = argv[1], .headers = invalid[i]};
        HttpResponse result = {0};
        CHECK(!HttpClient_Send(&bad, &result));
        CHECK(result.error_message != NULL && result.headers == NULL);
        HttpClient_FreeResponse(&result);
    }
    CHECK(HttpClient_ValidateHeaders(NULL, error, sizeof(error)));
    CHECK(HttpClient_ValidateHeaders("\n\r\n", error, sizeof(error)));
    char headers[512] =
        "X-Forge-Test: journal\r\nAccept: application/json\n"
        "X-Repeat: one\nX-Repeat: two\nX-Empty:\nAuthorization: Bearer sample:token\n";
    int post = strstr(argv[2], "post") != NULL;
    int override = strstr(argv[2], "override") != NULL;
    if (override)
    {
        strcat(headers, "cOnTeNt-TyPe: application/vnd.forge+json\n");
    }
    HttpRequest request = {.method = post ? HTTP_METHOD_POST : HTTP_METHOD_GET,
                           .url = argv[1],
                           .body = "{\"hello\":\"world\"}",
                           .content_type = "application/json",
                           .headers = headers};
    HttpResponse response = {0};
    int success = 0;
    if (strstr(argv[2], "async") != NULL)
    {
        HttpAsyncJob *job =
            HttpAsync_StartWithHeaders(request.method, request.url, request.body, request.headers);
        CHECK(job != NULL);
        /* Caller may immediately edit or close the tab: worker owns a copy. */
        memset(headers, 'z', strlen(headers));
        if (job)
        {
            bool ok = false;
            DWORD start = GetTickCount();
            while (!HttpAsync_TakeResult(job, &response, &ok))
            {
                if (GetTickCount() - start > 10000)
                {
                    HttpAsync_Dispose(job);
                    CHECK(0);
                    goto cleanup;
                }
                Sleep(1);
            }
            success = ok;
        }
    }
    else
    {
        success = HttpClient_Send(&request, &response);
    }
    CHECK(success);
    CHECK(response.status_code == 200);
    CHECK(response.body && strcmp(response.body, "{\"ok\":true}") == 0);
cleanup:
    HttpClient_FreeResponse(&response);
    HttpClient_Shutdown();
    return failed;
}
