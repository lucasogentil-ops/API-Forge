
#include "../src/http_client.h"

#include <stdio.h>

int main(void)
{
    if (!HttpClient_Init()) {
        fprintf(stderr, "Failed to initialize HTTP client.\n");
        return 1;
    }

    HttpRequest request = {
        .method = HTTP_METHOD_GET,
        .url = "https://httpbin.org/get",
        .body = NULL,
        .content_type = NULL
    };

    HttpResponse response = {0};

    int success = HttpClient_Send(&request, &response);

    if (success) {
        printf("HTTP Status: %ld\n", response.status_code);
        printf("Response:\n%s\n", response.body);

    } else {
        fprintf(
            stderr,
            "Request failed: %s\n",
            response.error_message != NULL
                ? response.error_message
                : "Unknown error"
        );
    }

    HttpClient_FreeResponse(&response);
    HttpClient_Shutdown();

    return success ? 0 : 1;
}
