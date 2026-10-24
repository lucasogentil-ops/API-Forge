#include "query_params.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
static int append(char *out,size_t cap,size_t *n,char c){if(*n+1>=cap)return 0;out[(*n)++]=c;out[*n]=0;return 1;}
static int encode(const char *s,size_t len,char *out,size_t cap,size_t *n){const char *hex="0123456789ABCDEF";for(size_t i=0;i<len;i++){unsigned char c=(unsigned char)s[i];if((isalnum(c)&&c<128) || c=='-'||c=='_'||c=='.'||c=='~'){if(!append(out,cap,n,(char)c))return 0;}else if(!append(out,cap,n,'%')||!append(out,cap,n,hex[c>>4])||!append(out,cap,n,hex[c&15]))return 0;}return 1;}
int Params_BuildURL(const char *base,const char *lines,char *out,size_t cap){if(!base||!lines||!out||!cap)return 0;size_t n=strlen(base);if(n>=cap)return 0;memcpy(out,base,n+1);const char *fragment=strchr(out,'#');size_t baseLen=fragment?(size_t)(fragment-out):n;char suffix[2048];if(fragment)snprintf(suffix,sizeof(suffix),"%s",fragment);else suffix[0]=0;out[baseLen]=0;n=baseLen;int first=(strchr(out,'?')==NULL);if(n && (out[n-1]=='?'||out[n-1]=='&'))first=2;
 while(*lines){const char *end=strchr(lines,'\n');if(!end)end=lines+strlen(lines);const char *eq=memchr(lines,'=',(size_t)(end-lines));const char *keyEnd=eq?eq:end;while(keyEnd>lines && keyEnd[-1]=='\r')keyEnd--;if(keyEnd>lines){if((first!=2 && !append(out,cap,&n,first?'?':'&'))||!encode(lines,(size_t)(keyEnd-lines),out,cap,&n)||!append(out,cap,&n,'=')||!encode(eq?eq+1:end,(size_t)(end-(eq?eq+1:end)),out,cap,&n))return 0;first=0;}lines=*end?end+1:end;}if(strlen(suffix)+n>=cap)return 0;strcpy(out+n,suffix);return 1;}
