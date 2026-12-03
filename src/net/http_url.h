#ifndef OBSINOS_HTTP_URL_H
#define OBSINOS_HTTP_URL_H

#include "../include/types.h"

#define HTTP_URL_HOST_CAP 128U
#define HTTP_URL_PATH_CAP 384U

typedef struct {
    bool tls;
    uint16_t port;
    char host[HTTP_URL_HOST_CAP];
    char path[HTTP_URL_PATH_CAP];
} HTTP_URL;

bool HttpUrlParse(const char* text, HTTP_URL* parsed);
/* Resolve absolute, scheme-relative, root-relative, query-relative, and path-relative references. */
bool HttpUrlResolve(const char* base, const char* location,
                    char* resolved, size_t resolved_capacity);

#endif
