
#include "http_async.h"

#include <windows.h>
#include <stdlib.h>
#include <string.h>

struct HttpAsyncJob
{
    HANDLE thread;
    HttpMethod method;
    char *url;
    char *body;
    HttpResponse response;
    bool success;
};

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

static DWORD WINAPI WorkerThread(LPVOID argument)
{
    HttpAsyncJob *job = argument;

    HttpRequest request = {
        .method = job->method,
        .url = job->url,
        .body = job->body,
        .content_type = job->method == HTTP_METHOD_POST
            ? "application/json"
            : NULL
    };

    job->success = HttpClient_Send(
        &request,
        &job->response
    ) != 0;

    return 0;
}

static HttpAsyncJob *StartRequest(
    HttpMethod method,
    const char *url,
    const char *body
)
{
    if (url == NULL)
    {
        return NULL;
    }

    if (method == HTTP_METHOD_POST && body == NULL)
    {
        return NULL;
    }

    HttpAsyncJob *job = calloc(1, sizeof(*job));

    if (job == NULL)
    {
        return NULL;
    }

    job->method = method;
    job->url = CopyString(url);

    if (job->url == NULL)
    {
        free(job);
        return NULL;
    }

    if (method == HTTP_METHOD_POST)
    {
        job->body = CopyString(body);

        if (job->body == NULL)
        {
            free(job->url);
            free(job);
            return NULL;
        }
    }

    job->thread = CreateThread(
        NULL,
        0,
        WorkerThread,
        job,
        0,
        NULL
    );

    if (job->thread == NULL)
    {
        free(job->body);
        free(job->url);
        free(job);
        return NULL;
    }

    return job;
}

HttpAsyncJob *HttpAsync_StartGet(const char *url)
{
    return StartRequest(
        HTTP_METHOD_GET,
        url,
        NULL
    );
}

HttpAsyncJob *HttpAsync_StartPost(
    const char *url,
    const char *json_body
)
{
    return StartRequest(
        HTTP_METHOD_POST,
        url,
        json_body
    );
}

bool HttpAsync_TakeResult(
    HttpAsyncJob *job,
    HttpResponse *response,
    bool *success
)
{
    if (job == NULL || response == NULL || success == NULL)
    {
        return false;
    }

    DWORD result = WaitForSingleObject(
        job->thread,
        0
    );

    if (result != WAIT_OBJECT_0)
    {
        return false;
    }

    *response = job->response;
    *success = job->success;

    memset(&job->response, 0, sizeof(job->response));

    CloseHandle(job->thread);

    free(job->body);
    free(job->url);
    free(job);

    return true;
}

void HttpAsync_Dispose(HttpAsyncJob *job)
{
    if (job == NULL)
    {
        return;
    }

    WaitForSingleObject(job->thread, INFINITE);

    CloseHandle(job->thread);

    HttpClient_FreeResponse(&job->response);

    free(job->body);
    free(job->url);
    free(job);
}
