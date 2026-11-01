#include "http_client.h"

#include <curl/curl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

typedef struct ResponseBuffer
{
    char *data;
    size_t size;
} ResponseBuffer;

static char *CopyString(const char *text)
{
    size_t length = strlen(text);
    char *copy = malloc(length + 1);

    if (copy != NULL)
    {
        memcpy(copy, text, length + 1);
    }

    return copy;
}

static size_t WriteCallback(char *incoming, size_t size, size_t count, void *userdata)
{
    ResponseBuffer *buffer = userdata;

    if (size != 0 && count > SIZE_MAX / size)
    {
        return 0;
    }

    size_t bytes = size * count;

    if (bytes > SIZE_MAX - buffer->size - 1)
    {
        return 0;
    }

    char *resized = realloc(buffer->data, buffer->size + bytes + 1);

    if (resized == NULL)
    {
        return 0;
    }

    buffer->data = resized;

    memcpy(buffer->data + buffer->size, incoming, bytes);

    buffer->size += bytes;
    buffer->data[buffer->size] = '\0';

    return bytes;
}

/* A new status line begins a response block (redirects, proxy CONNECT,
 * or informational responses). Keep only the final block, preserving
 * duplicate fields and their wire order. */
static size_t HeaderCallback(char *incoming, size_t size, size_t count, void *userdata)
{
    ResponseBuffer *buffer = userdata;
    if (size != 0 && count > SIZE_MAX / size)
    {
        return 0;
    }
    size_t bytes = size * count;
    if (bytes >= 5 && memcmp(incoming, "HTTP/", 5) == 0)
    {
        buffer->size = 0;
        if (buffer->data != NULL)
        {
            buffer->data[0] = '\0';
        }
    }
    return WriteCallback(incoming, size, count, userdata);
}

/* Header names use HTTP token characters. Reject folded lines and controls. */
static int IsHeaderToken(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           strchr("!#$%&'*+-.^_`|~", c) != NULL;
}

int HttpClient_ValidateHeaders(const char *headers, char *error, size_t capacity)
{
    if (error != NULL && capacity > 0)
    {
        error[0] = '\0';
    }
    if (headers == NULL)
    {
        return 1;
    }
    int line = 1;
    for (const char *start = headers; *start; line++)
    {
        const char *end = strchr(start, '\n');
        if (end == NULL)
        {
            end = start + strlen(start);
        }
        const char *limit = end;
        if (limit > start && limit[-1] == '\r')
        {
            limit--;
        }
        if (limit != start)
        {
            const char *colon = memchr(start, ':', (size_t)(limit - start));
            int valid = colon != NULL && colon > start;
            if (valid)
            {
                for (const char *p = start; p < colon; p++)
                {
                    if (!IsHeaderToken((unsigned char)*p))
                    {
                        valid = 0;
                    }
                }
                for (const char *p = colon + 1; p < limit; p++)
                {
                    if (((unsigned char)*p < 32 && *p != '\t') || *p == 127)
                    {
                        valid = 0;
                    }
                }
            }
            if (!valid)
            {
                if (error != NULL && capacity > 0)
                {
                    snprintf(error, capacity,
                             "Header line %d must use Name: Value without control characters.",
                             line);
                }
                return 0;
            }
        }
        start = *end ? end + 1 : end;
    }
    return 1;
}

static int BuildHeaders(const char *text, struct curl_slist **list, int *hasType)
{
    if (text == NULL)
    {
        return 1;
    }
    for (const char *start = text; *start;)
    {
        const char *end = strchr(start, '\n');
        if (end == NULL)
        {
            end = start + strlen(start);
        }
        const char *limit = end;
        if (limit > start && limit[-1] == '\r')
        {
            limit--;
        }
        size_t length = (size_t)(limit - start);
        if (length > 0)
        {
            char *field = malloc(length + 2);
            if (field == NULL)
            {
                return 0;
            }
            memcpy(field, start, length);
            field[length] = '\0';
            char *colon = strchr(field, ':');
            if ((size_t)(colon - field) == 12 && curl_strnequal(field, "Content-Type", 12))
            {
                *hasType = 1;
            }
            /* libcurl uses Name; to send an explicitly empty value. */
            char *value = colon + 1;
            while (*value == ' ' || *value == '\t')
            {
                value++;
            }
            if (*value == '\0')
            {
                colon[0] = ';';
                colon[1] = '\0';
            }
            struct curl_slist *next = curl_slist_append(*list, field);
            free(field);
            if (next == NULL)
            {
                return 0;
            }
            *list = next;
        }
        start = *end ? end + 1 : end;
    }
    return 1;
}

const char *HttpClient_ErrorTitle(HttpError error)
{
    switch (error)
    {
    case HTTP_ERROR_CANCELLED:
        return "Request Cancelled";
    case HTTP_ERROR_NONE:
        return "No network error";
    case HTTP_ERROR_INVALID_REQUEST:
        return "Invalid Request";
    case HTTP_ERROR_DNS:
        return "Hostname Not Found";
    case HTTP_ERROR_CONNECTION:
        return "Connection Failed";
    case HTTP_ERROR_TIMEOUT:
        return "Request Timed Out";
    case HTTP_ERROR_TLS:
        return "Secure Connection Failed";
    case HTTP_ERROR_REDIRECT:
        return "Redirect Failed";
    case HTTP_ERROR_TRANSFER:
        return "Transfer Interrupted";
    default:
        return "Internal Error";
    }
}

static void SetTransferError(HttpResponse *response, CURLcode code, const char *detail)
{
    const char *message;
    switch (code)
    {
    case CURLE_ABORTED_BY_CALLBACK:
        response->error = HTTP_ERROR_CANCELLED;
        message = "The request was cancelled.";
        break;
    case CURLE_URL_MALFORMAT:
    case CURLE_UNSUPPORTED_PROTOCOL:
        response->error = HTTP_ERROR_INVALID_REQUEST;
        message = "Check the URL. Only HTTP and HTTPS addresses are supported.";
        break;
    case CURLE_COULDNT_RESOLVE_HOST:
    case CURLE_COULDNT_RESOLVE_PROXY:
        response->error = HTTP_ERROR_DNS;
        message = "The server or proxy hostname could not be resolved. Check the address and "
                  "DNS/network settings.";
        break;
    case CURLE_COULDNT_CONNECT:
        response->error = HTTP_ERROR_CONNECTION;
        message = "Could not connect to the server. Check the host, port, and whether the server "
                  "is running.";
        break;
    case CURLE_OPERATION_TIMEDOUT:
        response->error = HTTP_ERROR_TIMEOUT;
        message = "The request exceeded its time limit. Check the connection or try again later.";
        break;
    case CURLE_PEER_FAILED_VERIFICATION:
    case CURLE_SSL_CONNECT_ERROR:
    case CURLE_SSL_CERTPROBLEM:
    case CURLE_SSL_CACERT_BADFILE:
        response->error = HTTP_ERROR_TLS;
        message =
            "The secure connection failed. Check the server certificate and HTTPS configuration.";
        break;
    case CURLE_TOO_MANY_REDIRECTS:
        response->error = HTTP_ERROR_REDIRECT;
        message = "The server exceeded the limit of 10 redirects. Check the endpoint for a "
                  "redirect loop.";
        break;
    case CURLE_OUT_OF_MEMORY:
    case CURLE_FAILED_INIT:
    case CURLE_WRITE_ERROR:
        response->error = HTTP_ERROR_INTERNAL;
        message = "The request could not be processed. Check available memory and try again.";
        break;
    default:
        response->error = HTTP_ERROR_TRANSFER;
        message =
            "The transfer did not complete. The server may have closed the connection; try again.";
        break;
    }
    response->transport_code = (long)code;
    response->error_message = CopyString(message);
    response->error_detail = CopyString(detail);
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

static int CheckCancellation(void *context, curl_off_t downloadTotal, curl_off_t downloadNow,
                             curl_off_t uploadTotal, curl_off_t uploadNow)
{
    (void)downloadTotal;
    (void)downloadNow;
    (void)uploadTotal;
    (void)uploadNow;
    const HttpRequest *request = context;
    return request->should_cancel && request->should_cancel(request->cancel_context);
}

/* Find the bundled trust store beside the Windows executable, not the CWD. */
#ifdef _WIN32
static int GetPortableCABundlePath(char *path, size_t capacity)
{
    if (capacity > MAXDWORD)
        return 0;

    DWORD length = GetModuleFileNameA(NULL, path, (DWORD)capacity);
    if (length == 0 || length >= capacity)
        return 0;

    char *backslash = strrchr(path, '\\');
    char *forward_slash = strrchr(path, '/');
    char *separator = backslash;
    if (forward_slash != NULL && (separator == NULL || forward_slash > separator))
        separator = forward_slash;
    if (separator == NULL)
        return 0;

    const char suffix[] = "\\certs\\ca-bundle.crt";
    size_t directory_length = (size_t)(separator - path);
    if (directory_length + sizeof(suffix) > capacity)
        return 0;

    memcpy(path + directory_length, suffix, sizeof(suffix));
    return 1;
}
#endif

/* Options shared by GET and POST. The buffers outlive curl_easy_perform. */
static void ConfigureTransfer(CURL *curl, const HttpRequest *request, ResponseBuffer *body,
                              ResponseBuffer *headers, char *errorBuffer)
{
    curl_easy_setopt(curl, CURLOPT_URL, request->url);
#ifdef _WIN32
    char ca_bundle_path[4096];
    if (GetPortableCABundlePath(ca_bundle_path, sizeof(ca_bundle_path)))
    {
        FILE *ca_file = fopen(ca_bundle_path, "rb");
        if (ca_file != NULL)
        {
            fclose(ca_file);
            curl_easy_setopt(curl, CURLOPT_CAINFO, ca_bundle_path);
        }
    }
#endif
    if (request->should_cancel)
    {
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, CheckCancellation);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, request);
    }
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, body);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errorBuffer);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, HeaderCallback);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, headers);

    /* Avoid requests hanging indefinitely. */
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS,
                     request->timeout_ms > 0 ? request->timeout_ms : 30000L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    /* Follow HTTP redirects. */
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L);

    /* Only permit HTTP and HTTPS URLs. */
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
}

/* On failure the caller still owns curl, the buffers, and the header list. */
static int ConfigurePost(CURL *curl, const HttpRequest *request, struct curl_slist **headers,
                         int has_content_type, HttpResponse *response)
{
    if (request->method == HTTP_METHOD_POST || request->method == HTTP_METHOD_PUT || request->method == HTTP_METHOD_PATCH)
    {
        const char *body = request->body != NULL ? request->body : "";

        const char *content_type =
            request->content_type != NULL ? request->content_type : "application/json";

        if (!has_content_type)
        {
            size_t content_type_length = strlen("Content-Type: ") + strlen(content_type) + 1;

            char *header = malloc(content_type_length);

            if (header == NULL)
            {
                response->error_message = CopyString("Failed to allocate request header.");
                return 0;
            }

            snprintf(header, content_type_length, "Content-Type: %s", content_type);

            struct curl_slist *next = curl_slist_append(*headers, header);
            free(header);

            if (next == NULL)
            {
                response->error_message = CopyString("Failed to allocate curl headers.");
                return 0;
            }

            *headers = next;
        }
        if (request->method == HTTP_METHOD_POST) curl_easy_setopt(curl, CURLOPT_POST, 1L);
        else curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, request->method == HTTP_METHOD_PUT ? "PUT" : "PATCH");
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)strlen(body));
    }

    return 1;
}

int HttpClient_Send(const HttpRequest *request, HttpResponse *response)
{
    if (response == NULL)
    {
        return 0;
    }

    memset(response, 0, sizeof(*response));
    response->error = HTTP_ERROR_INVALID_REQUEST;

    if (request == NULL || request->url == NULL || request->url[0] == '\0')
    {
        response->error_message = CopyString("Invalid HTTP request or empty URL.");
        return 0;
    }

    if (request->method < HTTP_METHOD_GET || request->method > HTTP_METHOD_DELETE)
    {
        response->error_message = CopyString("Unsupported HTTP method.");
        return 0;
    }

    if (request->timeout_ms < 0)
    {
        response->error_message = CopyString("Request timeout cannot be negative.");
        return 0;
    }

    char header_error[256];
    if (!HttpClient_ValidateHeaders(request->headers, header_error, sizeof(header_error)))
    {
        response->error_message = CopyString(header_error);
        return 0;
    }

    response->error = HTTP_ERROR_INTERNAL;
    CURL *curl = curl_easy_init();

    if (curl == NULL)
    {
        response->error_message = CopyString("Failed to initialize curl request.");
        return 0;
    }

    ResponseBuffer buffer = {0};
    ResponseBuffer response_headers = {0};

    buffer.data = malloc(1);

    if (buffer.data == NULL)
    {
        response->error_message = CopyString("Failed to allocate response memory.");
        curl_easy_cleanup(curl);
        return 0;
    }

    buffer.data[0] = '\0';

    char curl_error[CURL_ERROR_SIZE] = {0};

    ConfigureTransfer(curl, request, &buffer, &response_headers, curl_error);

    struct curl_slist *headers = NULL;
    int has_content_type = 0;
    if (!BuildHeaders(request->headers, &headers, &has_content_type))
    {
        response->error_message = CopyString("Failed to allocate request headers.");
        curl_slist_free_all(headers);
        free(buffer.data);
        curl_easy_cleanup(curl);
        return 0;
    }

    if (!ConfigurePost(curl, request, &headers, has_content_type, response))
    {
        curl_slist_free_all(headers);
        free(buffer.data);
        curl_easy_cleanup(curl);
        return 0;
    }

    if (request->method == HTTP_METHOD_DELETE) curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "DELETE");
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    CURLcode result = curl_easy_perform(curl);

    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response->status_code);

    double total_time_seconds = 0.0;
    if (curl_easy_getinfo(curl, CURLINFO_TOTAL_TIME, &total_time_seconds) == CURLE_OK)
    {
        response->response_time_ms = total_time_seconds * 1000.0;
    }

    if (result == CURLE_OK)
    {
        response->error = HTTP_ERROR_NONE;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response->status_code);

        response->body = buffer.data;
        response->body_size = buffer.size;
    }
    else
    {
        const char *message = curl_error[0] != '\0' ? curl_error : curl_easy_strerror(result);

        SetTransferError(response, result, message);

        free(buffer.data);
    }

    response->headers = response_headers.data;
    response->headers_size = response_headers.size;

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    return result == CURLE_OK;
}

void HttpClient_FreeResponse(HttpResponse *response)
{
    if (response == NULL)
    {
        return;
    }

    free(response->body);
    free(response->headers);
    free(response->error_message);
    free(response->error_detail);

    memset(response, 0, sizeof(*response));
}
