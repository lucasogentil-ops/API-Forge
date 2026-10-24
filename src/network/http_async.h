
#ifndef HTTP_ASYNC_H
#define HTTP_ASYNC_H

#include <stdbool.h>
#include "http_client.h"

typedef struct HttpAsyncJob HttpAsyncJob;

/* Copies the URL, body, and custom headers before starting the worker. */
HttpAsyncJob *HttpAsync_StartWithHeaders(HttpMethod method, const char *url, const char *body,
                                         const char *headers);

/* Start an asynchronous request with a per-request timeout in milliseconds. */
HttpAsyncJob *HttpAsync_StartWithTimeout(HttpMethod method, const char *url, const char *body,
                                        const char *headers, long timeout_ms);

/* Starts a GET request on a background thread. */
HttpAsyncJob *HttpAsync_StartGet(const char *url);

/* Starts a POST request with a JSON body on a background thread. */
HttpAsyncJob *HttpAsync_StartPost(const char *url, const char *json_body);

/*
 * Returns true once the request is complete.
 * The result is transferred to the caller.
 * After this returns true, the job pointer must not be reused.
 */
bool HttpAsync_TakeResult(HttpAsyncJob *job, HttpResponse *response, bool *success);

/* Request cancellation without waiting. Keep polling or dispose afterward. */
void HttpAsync_Cancel(HttpAsyncJob *job);

/* Cancels and joins the worker before releasing its resources. */
void HttpAsync_Dispose(HttpAsyncJob *job);

#endif
