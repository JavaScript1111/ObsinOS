#ifndef OBSINOS_NET_HTTP_H
#define OBSINOS_NET_HTTP_H

#include "../include/types.h"

typedef void (*NET_HTTP_CALLBACK)(int result, const char* response,
                                  size_t response_length, void* user_data);

/* A response that exceeded the fixed receive buffer is never reported as success. */
#define NET_HTTP_RESULT_TRUNCATED (-1000)

/* Single-connection HTTP/1.0 client. HTTPS uses verified TLS and a pinned CA set. */
bool NetHttpGet(const char* url, NET_HTTP_CALLBACK callback, void* user_data);
void NetHttpCancel(void* user_data);

#endif
