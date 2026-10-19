
#include "http_status.h"

const char *HttpStatus_Reason(long code)
{
    switch (code)
    {
    case 200:
        return "OK";
    case 201:
        return "Created";
    case 202:
        return "Accepted";
    case 204:
        return "No Content";
    case 301:
        return "Moved Permanently";
    case 302:
        return "Found";
    case 304:
        return "Not Modified";
    case 400:
        return "Bad Request";
    case 401:
        return "Unauthorized";
    case 403:
        return "Forbidden";
    case 404:
        return "Not Found";
    case 405:
        return "Method Not Allowed";
    case 408:
        return "Request Timeout";
    case 409:
        return "Conflict";
    case 415:
        return "Unsupported Media Type";
    case 422:
        return "Unprocessable Content";
    case 429:
        return "Too Many Requests";
    case 500:
        return "Internal Server Error";
    case 501:
        return "Not Implemented";
    case 502:
        return "Bad Gateway";
    case 503:
        return "Service Unavailable";
    case 504:
        return "Gateway Timeout";
    default:
        if (code >= 200 && code < 300)
        {
            return "Success";
        }
        if (code >= 300 && code < 400)
        {
            return "Redirection";
        }
        if (code >= 400 && code < 500)
        {
            return "Client Error";
        }
        if (code >= 500 && code < 600)
        {
            return "Server Error";
        }
        return "Unknown Status";
    }
}

int HttpStatus_IsSuccess(long code)
{
    return code >= 200 && code < 300;
}
