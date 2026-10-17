
#ifndef HTTP_CLIENT_H
#define HTTP_CLIENT_H

#include <stddef.h>

typedef enum HttpMethod {
    HTTP_METHOD_GET,
    HTTP_METHOD_POST
} HttpMethod;

typedef struct HttpRequest {
    HttpMethod method;
    const char *url;
    const char *body;
    const char *content_type;
} HttpRequest;

typedef struct HttpResponse {
    long status_code;
    char *body;
    size_t body_size;
    char *error_message;
} HttpResponse;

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
int HttpClient_Send(
    const HttpRequest *request,
    HttpResponse *response
);

/* Free memory allocated for the response. */
void HttpClient_FreeResponse(HttpResponse *response);

#endif
