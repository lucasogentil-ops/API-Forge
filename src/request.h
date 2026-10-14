
#ifndef REQUEST_H
#define REQUEST_H

#include <stdbool.h>
#include <stddef.h>

#define REQUEST_URL_CAPACITY 2048
#define REQUEST_MESSAGE_CAPACITY 256

typedef enum
{
    HTTP_METHOD_GET = 0,
    HTTP_METHOD_POST
} HttpMethod;

typedef enum
{
    REQUEST_IDLE = 0,
    REQUEST_ERROR,
    REQUEST_VALIDATED
} RequestStatus;

typedef struct
{
    HttpMethod method;
    RequestStatus status;

    char url[REQUEST_URL_CAPACITY];
    char message[REQUEST_MESSAGE_CAPACITY];
} RequestState;

void Request_Init(RequestState *request);

void Request_SetMethod(
    RequestState *request,
    HttpMethod method
);

void Request_SetURL(
    RequestState *request,
    const char *url
);

bool Request_ValidateURL(
    const char *url,
    char *error,
    size_t errorCapacity
);

bool Request_SendMock(RequestState *request);

const char *Request_MethodName(
    HttpMethod method
);

#endif
