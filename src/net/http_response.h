#ifndef OBSINOS_HTTP_RESPONSE_H
#define OBSINOS_HTTP_RESPONSE_H

#include "../include/types.h"

typedef enum {
    HTTP_RESPONSE_OK = 0,
    HTTP_RESPONSE_INCOMPLETE,
    HTTP_RESPONSE_INVALID,
    HTTP_RESPONSE_NO_SPACE
} HTTP_RESPONSE_PARSE_RESULT;

typedef struct {
    unsigned status_code;
    const uint8_t* headers;
    size_t headers_length;
    const uint8_t* body;
    size_t body_length;
    bool chunked;
} HTTP_RESPONSE_VIEW;

/* Parse a complete HTTP/1.x response. Chunked bodies are decoded into scratch. */
HTTP_RESPONSE_PARSE_RESULT HttpResponseParse(const uint8_t* data, size_t length,
                                              uint8_t* scratch, size_t scratch_capacity,
                                              HTTP_RESPONSE_VIEW* view);

/* Copy a bounded header value without its surrounding optional whitespace. */
bool HttpResponseGetHeader(const uint8_t* data, size_t length, const char* name,
                           char* value, size_t value_capacity);

#endif
