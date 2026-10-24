
#include "http_async.h"

#include <windows.h>
#include <stdlib.h>
#include <string.h>

struct HttpAsyncJob
{
    HANDLE thread;
    volatile LONG cancelled;
    long timeout_ms;
    HttpMethod method;
    char *url;
    char *body;
    char *headers;
    HttpResponse response;
    bool success;
};

/* Only call before a thread starts or after it has finished. The worker
 * reads these strings, so cancelling alone is not enough to free them. */
static void FreeFinishedJob(HttpAsyncJob *job)
{
    if (job->thread != NULL)
    {
        CloseHandle(job->thread);
    }
    HttpClient_FreeResponse(&job->response);
    free(job->headers);
    free(job->body);
    free(job->url);
    free(job);
}

static char *CopyString(const char *source)
{
    if (source == NULL)
    {
        return NULL;
    }

    size_t length = strlen(source) + 1;
    char *copy = malloc(length);

    if (copy != NULL)
    {
        memcpy(copy, source, length);
    }

    return copy;
}

static int IsCancelled(void *context)
{
    HttpAsyncJob *job = context;
    return InterlockedCompareExchange(&job->cancelled, 0, 0) != 0;
}

void HttpAsync_Cancel(HttpAsyncJob *job)
{
    if (job != NULL)
    {
        InterlockedExchange(&job->cancelled, 1);
    }
}

static DWORD WINAPI WorkerThread(LPVOID argument)
{
    HttpAsyncJob *job = argument;

    HttpRequest request = {.method = job->method,
                           .url = job->url,
                           .body = job->body,
                           .content_type =
                               (job->method == HTTP_METHOD_POST || job->method == HTTP_METHOD_PUT || job->method == HTTP_METHOD_PATCH) ? "application/json" : NULL,
                           .headers = job->headers,
                           .timeout_ms = job->timeout_ms,
                           .should_cancel = IsCancelled,
                           .cancel_context = job};

    job->success = HttpClient_Send(&request, &job->response) != 0;

    return 0;
}

HttpAsyncJob *HttpAsync_StartWithTimeout(HttpMethod method, const char *url, const char *body,
                                         const char *headers, long timeout_ms)
{
    if (url == NULL)
    {
        return NULL;
    }

    if ((method == HTTP_METHOD_POST || method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH) && body == NULL)
    {
        return NULL;
    }

    HttpAsyncJob *job = calloc(1, sizeof(*job));

    if (job == NULL)
    {
        return NULL;
    }

    job->method = method;
    job->timeout_ms = timeout_ms > 0 ? timeout_ms : 30000L;
    job->url = CopyString(url);

    if (job->url == NULL)
    {
        free(job);
        return NULL;
    }

    if (method == HTTP_METHOD_POST || method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH)
    {
        job->body = CopyString(body);

        if (job->body == NULL)
        {
            free(job->url);
            free(job);
            return NULL;
        }
    }

    job->headers = CopyString(headers ? headers : "");
    if (job->headers == NULL)
    {
        free(job->body);
        free(job->url);
        free(job);
        return NULL;
    }

    job->thread = CreateThread(NULL, 0, WorkerThread, job, 0, NULL);

    if (job->thread == NULL)
    {
        free(job->headers);
        free(job->body);
        free(job->url);
        free(job);
        return NULL;
    }

    return job;
}

HttpAsyncJob *HttpAsync_StartWithHeaders(HttpMethod method, const char *url, const char *body,
                                         const char *headers)
{
    return HttpAsync_StartWithTimeout(method, url, body, headers, 30000L);
}

HttpAsyncJob *HttpAsync_StartGet(const char *url)
{
    return HttpAsync_StartWithHeaders(HTTP_METHOD_GET, url, NULL, NULL);
}

HttpAsyncJob *HttpAsync_StartPost(const char *url, const char *json_body)
{
    return HttpAsync_StartWithHeaders(HTTP_METHOD_POST, url, json_body, NULL);
}

bool HttpAsync_TakeResult(HttpAsyncJob *job, HttpResponse *response, bool *success)
{
    if (job == NULL || response == NULL || success == NULL)
    {
        return false;
    }

    DWORD result = WaitForSingleObject(job->thread, 0);

    if (result != WAIT_OBJECT_0)
    {
        return false;
    }

    *response = job->response;
    *success = job->success;

    /* Ownership moved to the caller; FreeFinishedJob must not free it. */
    memset(&job->response, 0, sizeof(job->response));

    FreeFinishedJob(job);

    return true;
}

void HttpAsync_Dispose(HttpAsyncJob *job)
{
    if (job == NULL)
    {
        return;
    }

    HttpAsync_Cancel(job);
    WaitForSingleObject(job->thread, INFINITE);

    FreeFinishedJob(job);
}
