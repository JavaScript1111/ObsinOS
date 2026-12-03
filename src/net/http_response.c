#include "http_response.h"

#define HTTP_MAX_HEADER_BYTES 8192U

static bool is_space(uint8_t c) { return c == ' ' || c == '\t'; }
static uint8_t lower_ascii(uint8_t c) { return c >= 'A' && c <= 'Z' ? (uint8_t)(c + ('a' - 'A')) : c; }

static bool span_equal_ci(const uint8_t* data, size_t length, const char* text) {
    size_t i = 0;
    while (i < length && text[i]) {
        if (lower_ascii(data[i]) != (uint8_t)text[i]) return false;
        i++;
    }
    return i == length && text[i] == '\0';
}

static bool find_crlf(const uint8_t* data, size_t length, size_t start, size_t* end) {
    for (size_t i = start; i + 1 < length; i++) {
        if (data[i] == '\r' && data[i + 1] == '\n') { *end = i; return true; }
    }
    return false;
}

static bool parse_decimal(const uint8_t* text, size_t length, size_t* value) {
    if (length == 0) return false;
    size_t result = 0;
    for (size_t i = 0; i < length; i++) {
        if (text[i] < '0' || text[i] > '9') return false;
        size_t digit = (size_t)(text[i] - '0');
        if (result > (SIZE_MAX - digit) / 10U) return false;
        result = result * 10U + digit;
    }
    *value = result;
    return true;
}

static HTTP_RESPONSE_PARSE_RESULT decode_chunked(const uint8_t* data, size_t length,
                                                  uint8_t* output, size_t capacity,
                                                  size_t* output_length) {
    size_t input = 0, used = 0;
    for (;;) {
        size_t line_end;
        if (!find_crlf(data, length, input, &line_end)) return HTTP_RESPONSE_INCOMPLETE;
        size_t digits_end = input;
        while (digits_end < line_end && data[digits_end] != ';') digits_end++;
        if (digits_end == input) return HTTP_RESPONSE_INVALID;
        size_t chunk_size = 0;
        for (size_t i = input; i < digits_end; i++) {
            uint8_t c = data[i];
            unsigned digit;
            if (c >= '0' && c <= '9') digit = (unsigned)(c - '0');
            else if (lower_ascii(c) >= 'a' && lower_ascii(c) <= 'f') digit = (unsigned)(lower_ascii(c) - 'a' + 10);
            else return HTTP_RESPONSE_INVALID;
            if (chunk_size > (SIZE_MAX - digit) / 16U) return HTTP_RESPONSE_INVALID;
            chunk_size = chunk_size * 16U + digit;
        }
        input = line_end + 2;
        if (chunk_size == 0) {
            /* Trailer fields are ignored but must be syntactically line-terminated. */
            for (;;) {
                if (!find_crlf(data, length, input, &line_end)) return HTTP_RESPONSE_INCOMPLETE;
                if (line_end == input) { *output_length = used; return HTTP_RESPONSE_OK; }
                for (size_t i = input; i < line_end; i++) {
                    if (data[i] < 0x20 && data[i] != '\t') return HTTP_RESPONSE_INVALID;
                }
                input = line_end + 2;
            }
        }
        if (chunk_size > capacity - used) return HTTP_RESPONSE_NO_SPACE;
        if (chunk_size > length - input || length - input - chunk_size < 2)
            return HTTP_RESPONSE_INCOMPLETE;
        for (size_t i = 0; i < chunk_size; i++) output[used + i] = data[input + i];
        used += chunk_size;
        input += chunk_size;
        if (data[input] != '\r' || data[input + 1] != '\n') return HTTP_RESPONSE_INVALID;
        input += 2;
    }
}

HTTP_RESPONSE_PARSE_RESULT HttpResponseParse(const uint8_t* data, size_t length,
                                              uint8_t* scratch, size_t scratch_capacity,
                                              HTTP_RESPONSE_VIEW* view) {
    if (!data || !view) return HTTP_RESPONSE_INVALID;
    view->status_code = 0;
    view->headers = NULL;
    view->headers_length = 0;
    view->body = NULL;
    view->body_length = 0;
    view->chunked = false;

    size_t line_end;
    if (!find_crlf(data, length, 0, &line_end)) return HTTP_RESPONSE_INCOMPLETE;
    if (line_end < 12 || data[0] != 'H' || data[1] != 'T' || data[2] != 'T' ||
        data[3] != 'P' || data[4] != '/' || data[5] != '1' || data[6] != '.')
        return HTTP_RESPONSE_INVALID;
    if (data[7] != '0' && data[7] != '1') return HTTP_RESPONSE_INVALID;
    if (data[8] != ' ' || data[9] < '1' || data[9] > '5' ||
        data[10] < '0' || data[10] > '9' || data[11] < '0' || data[11] > '9')
        return HTTP_RESPONSE_INVALID;
    view->status_code = (unsigned)(data[9] - '0') * 100U +
                        (unsigned)(data[10] - '0') * 10U + (unsigned)(data[11] - '0');

    size_t content_length = 0;
    bool have_content_length = false, have_transfer_encoding = false;
    size_t headers_start = line_end + 2;
    size_t cursor = headers_start;
    for (;;) {
        if (cursor > HTTP_MAX_HEADER_BYTES || cursor > length) return HTTP_RESPONSE_INVALID;
        if (!find_crlf(data, length, cursor, &line_end)) return HTTP_RESPONSE_INCOMPLETE;
        if (line_end == cursor) {
            cursor += 2;
            view->headers = data + headers_start;
            view->headers_length = cursor - headers_start;
            break;
        }
        size_t colon = cursor;
        while (colon < line_end && data[colon] != ':') colon++;
        if (colon == cursor || colon == line_end) return HTTP_RESPONSE_INVALID;
        size_t name_len = colon - cursor;
        size_t value_start = colon + 1, value_end = line_end;
        while (value_start < value_end && is_space(data[value_start])) value_start++;
        while (value_end > value_start && is_space(data[value_end - 1])) value_end--;
        if (span_equal_ci(data + cursor, name_len, "content-length")) {
            size_t parsed;
            if (!parse_decimal(data + value_start, value_end - value_start, &parsed) ||
                (have_content_length && content_length != parsed)) return HTTP_RESPONSE_INVALID;
            content_length = parsed;
            have_content_length = true;
        } else if (span_equal_ci(data + cursor, name_len, "transfer-encoding")) {
            if (!span_equal_ci(data + value_start, value_end - value_start, "chunked") ||
                have_transfer_encoding) return HTTP_RESPONSE_INVALID;
            have_transfer_encoding = true;
        }
        cursor = line_end + 2;
    }

    if (have_transfer_encoding && have_content_length) return HTTP_RESPONSE_INVALID;
    if (have_transfer_encoding) {
        if (!scratch && scratch_capacity != 0) return HTTP_RESPONSE_INVALID;
        size_t decoded_length = 0;
        HTTP_RESPONSE_PARSE_RESULT result = decode_chunked(data + cursor, length - cursor,
                                                            scratch, scratch_capacity,
                                                            &decoded_length);
        if (result != HTTP_RESPONSE_OK) return result;
        view->body = scratch;
        view->body_length = decoded_length;
        view->chunked = true;
        return HTTP_RESPONSE_OK;
    }

    size_t available = length - cursor;
    if (have_content_length && available < content_length) return HTTP_RESPONSE_INCOMPLETE;
    view->body = data + cursor;
    view->body_length = have_content_length ? content_length : available;
    return HTTP_RESPONSE_OK;
}

bool HttpResponseGetHeader(const uint8_t* data, size_t length, const char* name,
                           char* value, size_t value_capacity) {
    if (!data || !name || !*name || !value || value_capacity == 0) return false;
    value[0] = '\0';
    size_t line_end;
    if (!find_crlf(data, length, 0, &line_end)) return false;
    size_t cursor = line_end + 2;
    while (cursor < length) {
        if (!find_crlf(data, length, cursor, &line_end)) return false;
        if (line_end == cursor) return false;
        size_t colon = cursor;
        while (colon < line_end && data[colon] != ':') colon++;
        if (colon == line_end) return false;
        if (span_equal_ci(data + cursor, colon - cursor, name)) {
            size_t start = colon + 1;
            size_t end = line_end;
            while (start < end && is_space(data[start])) start++;
            while (end > start && is_space(data[end - 1])) end--;
            size_t length_out = end - start;
            if (length_out == 0 || length_out >= value_capacity) return false;
            for (size_t i = 0; i < length_out; i++) {
                uint8_t c = data[start + i];
                if (c < 0x20 || c == 0x7f) return false;
                value[i] = (char)c;
            }
            value[length_out] = '\0';
            return true;
        }
        cursor = line_end + 2;
    }
    return false;
}
