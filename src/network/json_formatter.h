#ifndef JSON_FORMATTER_H
#define JSON_FORMATTER_H

/* Returns a newly allocated formatted JSON string.
 * Returns NULL if the input is not valid JSON or allocation fails.
 * The caller must release the result using JsonFormatter_Free().
 */
char *JsonFormatter_Format(const char *text);

void JsonFormatter_Free(char *text);

#endif