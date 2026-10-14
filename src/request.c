
#include "request.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>

void Request_Init(RequestState *request)
{
    *request = (RequestState){0};

    request->method = HTTP_METHOD_GET;
    request->status = REQUEST_IDLE;
}

void Request_SetMethod(
    RequestState *request,
    HttpMethod method
)
{
    if (request->method != method)
    {
        request->method = method;
        request->status = REQUEST_IDLE;
        request->message[0] = '\0';
    }
}

void Request_SetURL(
    RequestState *request,
    const char *url
)
{
    if (strcmp(request->url, url) != 0)
    {
        snprintf(
            request->url,
            sizeof(request->url),
            "%s",
            url
        );

        request->status = REQUEST_IDLE;
        request->message[0] = '\0';
    }
}

static void SetError(
    char *error,
    size_t capacity,
    const char *message
)
{
    if (capacity > 0 && error != NULL)
    {
        snprintf(error, capacity, "%s", message);
    }
}

bool Request_ValidateURL(
    const char *url,
    char *error,
    size_t errorCapacity
)
{
    if (url == NULL || url[0] == '\0')
    {
        SetError(
            error,
            errorCapacity,
            "Please enter a request URL."
        );

        return false;
    }

    const char *host = NULL;

    if (strncmp(url, "https://", 8) == 0)
    {
        host = url + 8;
    }
    else if (strncmp(url, "http://", 7) == 0)
    {
        host = url + 7;
    }
    else
    {
        SetError(
            error,
            errorCapacity,
            "URL must start with http:// or https://"
        );

        return false;
    }

    if (*host == '\0' ||
        *host == '/' ||
        *host == '?' ||
        *host == '#')
    {
        SetError(
            error,
            errorCapacity,
            "Please enter a valid hostname."
        );

        return false;
    }

    // Check that the hostname contains
    // no spaces or invalid control characters.
    const char *cursor = host;

    while (*cursor != '\0' &&
           *cursor != '/' &&
           *cursor != '?' &&
           *cursor != '#')
    {
        if (isspace((unsigned char)*cursor))
        {
            SetError(
                error,
                errorCapacity,
                "URL hostname cannot contain spaces."
            );

            return false;
        }

        cursor++;
    }

    // Basic prototype validation only.
    // libcurl will perform full URL parsing
    // when HTTP networking is introduced.
    SetError(error, errorCapacity, "");

    return true;
}

bool Request_SendMock(RequestState *request)
{
    char error[REQUEST_MESSAGE_CAPACITY];

    if (!Request_ValidateURL(
        request->url,
        error,
        sizeof(error)
    ))
    {
        request->status = REQUEST_ERROR;

        snprintf(
            request->message,
            sizeof(request->message),
            "%s",
            error
        );

        return false;
    }

    request->status = REQUEST_VALIDATED;

    snprintf(
        request->message,
        sizeof(request->message),
        "Request validated (simulation only)."
    );

    return true;
}

const char *Request_MethodName(
    HttpMethod method
)
{
    return method == HTTP_METHOD_POST
        ? "POST"
        : "GET";
}
