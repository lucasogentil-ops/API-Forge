
#ifndef HTTP_CLIENT_H
#define HTTP_CLIENT_H

#include <stddef.h>

typedef enum HttpMethod
{
    HTTP_METHOD_GET,
    HTTP_METHOD_POST,
    HTTP_METHOD_PUT,
    HTTP_METHOD_PATCH,
    HTTP_METHOD_DELETE
} HttpMethod;

typedef enum HttpError
{
    HTTP_ERROR_NONE = 0,
    HTTP_ERROR_INVALID_REQUEST,
    HTTP_ERROR_DNS,
    HTTP_ERROR_CONNECTION,
    HTTP_ERROR_TIMEOUT,
    HTTP_ERROR_TLS,
    HTTP_ERROR_REDIRECT,
    HTTP_ERROR_TRANSFER,
    HTTP_ERROR_INTERNAL,
    HTTP_ERROR_CANCELLED
} HttpError;

const char *HttpClient_ErrorTitle(HttpError error);

typedef struct HttpRequest
{
    HttpMethod method;
    const char *url;
    const char *body;
    const char *content_type;
    /* Optional newline-separated Name: Value fields. */
    const char *headers;
    /* Zero uses the normal 30-second timeout; negative values are invalid. */
    long timeout_ms;
    /* Optional cooperative cancellation callback; nonzero stops the transfer. */
    int (*should_cancel)(void *context);
    void *cancel_context;
} HttpRequest;

typedef struct HttpResponse
{
    long status_code;
    double response_time_ms;
    char *body;
    size_t body_size;
    char *headers;
    size_t headers_size;
    HttpError error;
    long transport_code;
    char *error_message;
    char *error_detail;
} HttpResponse;

/* Validate optional newline-separated request headers; return 1 if valid. */
int HttpClient_ValidateHeaders(const char *headers, char *error, size_t capacity);

/* Initialize libcurl. Call once at application startup. */
int HttpClient_Init(void);

/* Release libcurl global resources at shutdown. */
void HttpClient_Shutdown(void);

/*
 * Perform a synchronous HTTP request.
 *
 * Returns 1 when libcurl completes the transfer.
 * Returns 0 on a networking or internal error.
 *
 * A completed HTTP 404 or 500 still returns 1.
 * Check response->status_code for the HTTP status.
 *
 * The caller must free response-owned memory using
 * HttpClient_FreeResponse().
 */
int HttpClient_Send(const HttpRequest *request, HttpResponse *response);

/* Free memory allocated for the response. */
void HttpClient_FreeResponse(HttpResponse *response);

#endif
