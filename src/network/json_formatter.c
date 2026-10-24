#include "json_formatter.h"

#include <cjson/cJSON.h>
#include <stddef.h>

char *JsonFormatter_Format(const char *text)
{
    if (text == NULL)
    {
        return NULL;
    }

    cJSON *json = cJSON_ParseWithOpts(text, NULL, 1);

    if (json == NULL)
    {
        return NULL;
    }

    char *formatted = cJSON_Print(json);

    cJSON_Delete(json);

    return formatted;
}

void JsonFormatter_Free(char *text)
{
    cJSON_free(text);
}