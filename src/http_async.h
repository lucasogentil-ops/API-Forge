
#ifndef HTTP_ASYNC_H
#define HTTP_ASYNC_H

#include <stdbool.h>
#include "http_client.h"

typedef struct HttpAsyncJob HttpAsyncJob;

/* Starts a GET request on a background thread. */
HttpAsyncJob *HttpAsync_StartGet(const char *url);

/* Starts a POST request with a JSON body on a background thread. */
HttpAsyncJob *HttpAsync_StartPost(const char *url, const char *json_body);

/*
 * Returns true once the request is complete.
 * The result is transferred to the caller.
 * After this returns true, the job pointer must not be reused.
 */
bool HttpAsync_TakeResult(
    HttpAsyncJob *job,
    HttpResponse *response,
    bool *success
);

/* Waits for a job, then releases all its resources. */
void HttpAsync_Dispose(HttpAsyncJob *job);

#endif
