
#include "http_client.h"

#include <curl/curl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct ResponseBuffer {
    char *data;
    size_t size;
} ResponseBuffer;

static char *CopyString(const char *text)
{
    size_t length = strlen(text);
    char *copy = malloc(length + 1);

    if (copy != NULL) {
        memcpy(copy, text, length + 1);
    }

    return copy;
}

static size_t WriteCallback(
    char *incoming,
    size_t size,
    size_t count,
    void *userdata
)
{
    ResponseBuffer *buffer = userdata;

    if (size != 0 && count > SIZE_MAX / size) {
        return 0;
    }

    size_t bytes = size * count;

    if (bytes > SIZE_MAX - buffer->size - 1) {
        return 0;
    }

    char *resized = realloc(
        buffer->data,
        buffer->size + bytes + 1
    );

    if (resized == NULL) {
        return 0;
    }

    buffer->data = resized;

    memcpy(buffer->data + buffer->size, incoming, bytes);

    buffer->size += bytes;
    buffer->data[buffer->size] = '\0';

    return bytes;
}

int HttpClient_Init(void)
{
    CURLcode result = curl_global_init(CURL_GLOBAL_DEFAULT);

    return result == CURLE_OK;
}

void HttpClient_Shutdown(void)
{
    curl_global_cleanup();
}

int HttpClient_Send(
    const HttpRequest *request,
    HttpResponse *response
)
{
    if (response == NULL) {
        return 0;
    }

    memset(response, 0, sizeof(*response));

    if (request == NULL ||
        request->url == NULL ||
        request->url[0] == '\0') {
        response->error_message = CopyString(
            "Invalid HTTP request or empty URL."
        );
        return 0;
    }

    if (request->method != HTTP_METHOD_GET &&
        request->method != HTTP_METHOD_POST) {
        response->error_message = CopyString(
            "Unsupported HTTP method."
        );
        return 0;
    }

    CURL *curl = curl_easy_init();

    if (curl == NULL) {
        response->error_message = CopyString(
            "Failed to initialize curl request."
        );
        return 0;
    }

    ResponseBuffer buffer = {0};

    buffer.data = malloc(1);

    if (buffer.data == NULL) {
        response->error_message = CopyString(
            "Failed to allocate response memory."
        );
        curl_easy_cleanup(curl);
        return 0;
    }

    buffer.data[0] = '\0';

    char curl_error[CURL_ERROR_SIZE] = {0};

    curl_easy_setopt(curl, CURLOPT_URL, request->url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buffer);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, curl_error);

    /* Avoid requests hanging indefinitely. */
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);

    /* Follow HTTP redirects. */
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

    /* Only permit HTTP and HTTPS URLs. */
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");

    struct curl_slist *headers = NULL;

    if (request->method == HTTP_METHOD_POST) {
        const char *body = request->body != NULL
            ? request->body
            : "";

        const char *content_type = request->content_type != NULL
            ? request->content_type
            : "application/json";

        size_t content_type_length =
            strlen("Content-Type: ") + strlen(content_type) + 1;

        char *header = malloc(content_type_length);

        if (header == NULL) {
            response->error_message = CopyString(
                "Failed to allocate request header."
            );
            free(buffer.data);
            curl_easy_cleanup(curl);
            return 0;
        }

        snprintf(
            header,
            content_type_length,
            "Content-Type: %s",
            content_type
        );

        headers = curl_slist_append(NULL, header);
        free(header);

        if (headers == NULL) {
            response->error_message = CopyString(
                "Failed to allocate curl headers."
            );
            free(buffer.data);
            curl_easy_cleanup(curl);
            return 0;
        }

        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
        curl_easy_setopt(
            curl,
            CURLOPT_POSTFIELDSIZE_LARGE,
            (curl_off_t)strlen(body)
        );
    }

    CURLcode result = curl_easy_perform(curl);

    if (result == CURLE_OK) {
        curl_easy_getinfo(
            curl,
            CURLINFO_RESPONSE_CODE,
            &response->status_code
        );

        response->body = buffer.data;
        response->body_size = buffer.size;
    } else {
        const char *message = curl_error[0] != '\0'
            ? curl_error
            : curl_easy_strerror(result);

        response->error_message = CopyString(message);

        free(buffer.data);
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    return result == CURLE_OK;
}

void HttpClient_FreeResponse(HttpResponse *response)
{
    if (response == NULL) {
        return;
    }

    free(response->body);
    free(response->error_message);

    memset(response, 0, sizeof(*response));
}
