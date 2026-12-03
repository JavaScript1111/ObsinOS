#include <assert.h>
#include <string.h>
#include "../src/net/http_response.h"

static void test_content_length(void) {
    static const uint8_t response[] =
        "HTTP/1.1 200 OK\r\nContent-Length: 5\r\nX-Test: yes\r\n\r\nhello";
    HTTP_RESPONSE_VIEW view;
    uint8_t scratch[32];
    assert(HttpResponseParse(response, sizeof(response) - 1, scratch, sizeof(scratch), &view) == HTTP_RESPONSE_OK);
    assert(view.status_code == 200 && !view.chunked && view.body_length == 5);
    assert(memcmp(view.body, "hello", 5) == 0);
}

static void test_chunked_and_trailers(void) {
    static const uint8_t response[] =
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: Chunked\r\n\r\n"
        "4;tag=x\r\nWiki\r\n5\r\npedia\r\n0\r\nX-End: done\r\n\r\n";
    HTTP_RESPONSE_VIEW view;
    uint8_t scratch[32];
    assert(HttpResponseParse(response, sizeof(response) - 1, scratch, sizeof(scratch), &view) == HTTP_RESPONSE_OK);
    assert(view.status_code == 200 && view.chunked && view.body_length == 9);
    assert(memcmp(view.body, "Wikipedia", 9) == 0);
}

static void test_incomplete_and_malformed(void) {
    static const uint8_t incomplete[] = "HTTP/1.0 200 OK\r\nContent-Length: 8\r\n\r\nshort";
    static const uint8_t bad_length[] = "HTTP/1.1 200 OK\r\nContent-Length: 1x\r\n\r\nx";
    static const uint8_t conflicting[] =
        "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n";
    HTTP_RESPONSE_VIEW view;
    uint8_t scratch[8];
    assert(HttpResponseParse(incomplete, sizeof(incomplete) - 1, scratch, sizeof(scratch), &view) == HTTP_RESPONSE_INCOMPLETE);
    assert(HttpResponseParse(bad_length, sizeof(bad_length) - 1, scratch, sizeof(scratch), &view) == HTTP_RESPONSE_INVALID);
    assert(HttpResponseParse(conflicting, sizeof(conflicting) - 1, scratch, sizeof(scratch), &view) == HTTP_RESPONSE_INVALID);
}

static void test_header_lookup(void) {
    static const uint8_t response[] =
        "HTTP/1.1 302 Found\r\nLocation:  ../login?q=1  \r\nX-Test: ok\r\n\r\n";
    char value[64];
    assert(HttpResponseGetHeader(response, sizeof(response) - 1, "location", value, sizeof(value)));
    assert(strcmp(value, "../login?q=1") == 0);
    assert(!HttpResponseGetHeader(response, sizeof(response) - 1, "missing", value, sizeof(value)));
    assert(!HttpResponseGetHeader(response, sizeof(response) - 1, "location", value, 4));
}

static void test_chunk_bounds(void) {
    static const uint8_t incomplete[] = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nabc";
    static const uint8_t too_large[] = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nabcde\r\n0\r\n\r\n";
    HTTP_RESPONSE_VIEW view;
    uint8_t scratch[8];
    assert(HttpResponseParse(incomplete, sizeof(incomplete) - 1, scratch, sizeof(scratch), &view) == HTTP_RESPONSE_INCOMPLETE);
    assert(HttpResponseParse(too_large, sizeof(too_large) - 1, scratch, 4, &view) == HTTP_RESPONSE_NO_SPACE);
}

int main(void) {
    test_content_length();
    test_chunked_and_trailers();
    test_incomplete_and_malformed();
    test_chunk_bounds();
    test_header_lookup();
    return 0;
}
