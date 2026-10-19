#include "http_client.h"
#include <stdio.h>
#include <string.h>

#define CHECK(condition)                                                                           \
    do                                                                                             \
    {                                                                                              \
        if (!(condition))                                                                          \
        {                                                                                          \
            fprintf(stderr, "Failed: %s (line %d)\n", #condition, __LINE__);                       \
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
    HttpRequest request = {.method =
                               strcmp(argv[2], "post") == 0 ? HTTP_METHOD_POST : HTTP_METHOD_GET,
                           .url = argv[1],
                           .body = "{\"hello\":\"world\"}",
                           .content_type = "application/json"};
    HttpResponse response = {0};
    int success = HttpClient_Send(&request, &response);
    if (!success)
    {
        fprintf(stderr, "HTTP error: %s\n",
                response.error_message ? response.error_message : "unknown");
    }
    CHECK(success);
    CHECK(response.headers != NULL);
    if (response.headers != NULL)
    {
        CHECK(response.headers_size == strlen(response.headers));
        CHECK(strstr(response.headers, "Content-Type: application/json\r\n") != NULL);
        CHECK(strstr(response.headers, "Set-Cookie: first=1\r\n") != NULL);
        CHECK(strstr(response.headers, "Set-Cookie: second=2\r\n") != NULL);
        CHECK(strstr(response.headers, "X-Redirect-Only") == NULL);
        CHECK(strstr(response.headers, "100 Continue") == NULL);
    }
    CHECK(response.status_code == (strcmp(argv[2], "error") == 0   ? 404
                                   : strcmp(argv[2], "empty") == 0 ? 204
                                                                   : 200));
    CHECK(response.body != NULL);
    if (response.body != NULL)
    {
        CHECK(strcmp(response.body, strcmp(argv[2], "empty") == 0 ? "" : "{\"ok\":true}") == 0);
        CHECK(strstr(response.body, "Set-Cookie") == NULL);
    }
    HttpClient_FreeResponse(&response);
    CHECK(response.headers == NULL && response.headers_size == 0);
    CHECK(response.body == NULL && response.body_size == 0);
    HttpClient_FreeResponse(&response);
    HttpClient_Shutdown();
    return failed;
}
