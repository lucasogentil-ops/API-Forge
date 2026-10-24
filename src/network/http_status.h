
#ifndef HTTP_STATUS_H
#define HTTP_STATUS_H

const char *HttpStatus_Reason(long status_code);
int HttpStatus_IsSuccess(long status_code);

#endif
