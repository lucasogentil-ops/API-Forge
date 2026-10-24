#ifndef QUERY_PARAMS_H
#define QUERY_PARAMS_H
#include <stddef.h>
/* Lines of key=value; empty lines ignored; values URL-encoded. */
int Params_BuildURL(const char *base,const char *lines,char *out,size_t cap);
#endif
