#include "http_url.h"
#include "../include/rtl.h"

static uint8_t lower_ascii(uint8_t c) { return c >= 'A' && c <= 'Z' ? (uint8_t)(c + ('a' - 'A')) : c; }

static bool prefix_ci(const char* text, const char* prefix) {
    while (*prefix) {
        if (!*text || lower_ascii((uint8_t)*text) != (uint8_t)*prefix) return false;
        text++;
        prefix++;
    }
    return true;
}

static bool valid_host(const char* host, size_t length) {
    if (length == 0 || length > 253) return false;
    size_t label_length = 0;
    char previous = '\0';
    for (size_t i = 0; i < length; i++) {
        char c = host[i];
        bool alpha_num = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                         (c >= '0' && c <= '9');
        if (c == '.') {
            if (label_length == 0 || label_length > 63 || previous == '-') return false;
            label_length = 0;
        } else {
            if (!alpha_num && c != '-') return false;
            if (label_length == 0 && c == '-') return false;
            label_length++;
        }
        previous = c;
    }
    return label_length != 0 && label_length <= 63 && previous != '-';
}

static bool parse_port(const char* text, size_t length, uint16_t* port) {
    if (length == 0 || !port) return false;
    uint32_t value = 0;
    for (size_t i = 0; i < length; i++) {
        if (text[i] < '0' || text[i] > '9') return false;
        uint32_t digit = (uint32_t)(text[i] - '0');
        if (value > (65535U - digit) / 10U) return false;
        value = value * 10U + digit;
    }
    if (value == 0) return false;
    *port = (uint16_t)value;
    return true;
}

bool HttpUrlParse(const char* text, HTTP_URL* parsed) {
    if (!text || !parsed) return false;
    HTTP_URL result = {0};
    const char* authority;
    if (prefix_ci(text, "http://")) {
        authority = text + 7;
        result.port = 80;
    } else if (prefix_ci(text, "https://")) {
        authority = text + 8;
        result.tls = true;
        result.port = 443;
    } else {
        return false;
    }

    const char* end = authority;
    while (*end && *end != '/' && *end != '?' && *end != '#') end++;
    const char* colon = NULL;
    for (const char* p = authority; p < end; p++) {
        uint8_t c = (uint8_t)*p;
        if (c <= 0x20 || c == 0x7f || *p == '@') return false;
        if (*p == ':') {
            if (colon) return false; /* IPv6 literals are outside this IPv4-only client. */
            colon = p;
        }
    }
    const char* host_end = colon ? colon : end;
    size_t host_length = (size_t)(host_end - authority);
    if (host_length >= sizeof(result.host) || !valid_host(authority, host_length)) return false;
    memcpy(result.host, authority, host_length);
    result.host[host_length] = '\0';
    if (colon && !parse_port(colon + 1, (size_t)(end - colon - 1), &result.port)) return false;

    const char* path = end;
    size_t path_length = 0;
    if (*path == '\0' || *path == '#') {
        result.path[0] = '/';
        result.path[1] = '\0';
    } else {
        while (path[path_length] && path[path_length] != '#') {
            uint8_t c = (uint8_t)path[path_length];
            if (c <= 0x20 || c == 0x7f) return false;
            path_length++;
        }
        size_t prefix = *path == '?' ? 1 : 0;
        if (path_length + prefix >= sizeof(result.path)) return false;
        if (prefix) result.path[0] = '/';
        memcpy(result.path + prefix, path, path_length);
        result.path[path_length + prefix] = '\0';
    }
    *parsed = result;
    return true;
}

static bool append_bytes(char* out, size_t capacity, size_t* used,
                         const char* bytes, size_t length) {
    if (length >= capacity || *used > capacity - length - 1U) return false;
    memcpy(out + *used, bytes, length);
    *used += length;
    out[*used] = '\0';
    return true;
}

static bool append_port(char* out, size_t capacity, size_t* used, uint16_t port) {
    char digits[5];
    size_t count = 0;
    do {
        digits[count++] = (char)('0' + (port % 10U));
        port = (uint16_t)(port / 10U);
    } while (port != 0 && count < sizeof(digits));
    if (*used > capacity || count + 1U >= capacity - *used) return false;
    out[(*used)++] = ':';
    while (count != 0) out[(*used)++] = digits[--count];
    out[*used] = '\0';
    return true;
}

static bool normalize_path(const char* path, size_t length,
                           char* out, size_t capacity) {
    if (!path || !out || capacity < 2 || length == 0 || path[0] != '/') return false;
    size_t query = 0;
    while (query < length && path[query] != '?') query++;
    bool trailing_slash = path[query - 1U] == '/' ||
        (query >= 2U && path[query - 1U] == '.' && path[query - 2U] == '/') ||
        (query >= 3U && path[query - 1U] == '.' && path[query - 2U] == '.' &&
         path[query - 3U] == '/');
    size_t segment_marks[128];
    size_t segment_count = 0;
    size_t used = 1;
    out[0] = '/';
    out[1] = '\0';
    size_t cursor = 1;
    while (cursor < query) {
        while (cursor < query && path[cursor] == '/') cursor++;
        size_t start = cursor;
        while (cursor < query && path[cursor] != '/') cursor++;
        size_t segment_length = cursor - start;
        if (segment_length == 0) continue;
        if (segment_length == 1 && path[start] == '.') continue;
        if (segment_length == 2 && path[start] == '.' && path[start + 1] == '.') {
            if (segment_count != 0) {
                used = segment_marks[--segment_count];
                if (used == 0) used = 1;
                out[used] = '\0';
            }
            continue;
        }
        if (segment_count >= sizeof(segment_marks) / sizeof(segment_marks[0])) return false;
        size_t restore = used;
        if (used > 1 && out[used - 1] != '/') {
            if (used + 1U >= capacity) return false;
            out[used++] = '/';
        }
        if (segment_length >= capacity || used > capacity - segment_length - 1U) return false;
        segment_marks[segment_count++] = restore;
        memcpy(out + used, path + start, segment_length);
        used += segment_length;
        out[used] = '\0';
    }
    if (trailing_slash && used > 0 && out[used - 1U] != '/') {
        if (used + 1U >= capacity) return false;
        out[used++] = '/';
        out[used] = '\0';
    }
    if (query < length) {
        size_t query_length = length - query;
        if (query_length >= capacity || used > capacity - query_length - 1U) return false;
        memcpy(out + used, path + query, query_length);
        used += query_length;
        out[used] = '\0';
    }
    return true;
}

bool HttpUrlResolve(const char* base, const char* location,
                    char* resolved, size_t resolved_capacity) {
    if (!base || !location || !resolved || resolved_capacity == 0) return false;
    resolved[0] = '\0';
    HTTP_URL base_url;
    if (!HttpUrlParse(base, &base_url)) return false;

    size_t location_length = 0;
    while (location[location_length] && location[location_length] != '#') {
        uint8_t c = (uint8_t)location[location_length];
        if (c <= 0x20 || c == 0x7f) return false;
        location_length++;
    }
    if (location_length == 0) return false;

    if (prefix_ci(location, "http://") || prefix_ci(location, "https://")) {
        HTTP_URL absolute;
        if (!HttpUrlParse(location, &absolute) || location_length >= resolved_capacity)
            return false;
        memcpy(resolved, location, location_length);
        resolved[location_length] = '\0';
        return true;
    }
    /* Do not reinterpret non-HTTP absolute URIs (for example javascript:) as paths. */
    size_t scheme_probe = 0;
    while (scheme_probe < location_length && location[scheme_probe] != ':' &&
           location[scheme_probe] != '/' && location[scheme_probe] != '?')
        scheme_probe++;
    if (scheme_probe < location_length && location[scheme_probe] == ':') {
        bool valid_scheme = scheme_probe != 0 &&
            ((location[0] >= 'A' && location[0] <= 'Z') ||
             (location[0] >= 'a' && location[0] <= 'z'));
        for (size_t i = 1; valid_scheme && i < scheme_probe; i++) {
            char c = location[i];
            if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                  (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.'))
                valid_scheme = false;
        }
        if (valid_scheme) return false;
    }

    char scheme[8];
    const char* scheme_text = base_url.tls ? "https:" : "http:";
    size_t scheme_length = base_url.tls ? 6U : 5U;
    memcpy(scheme, scheme_text, scheme_length);
    scheme[scheme_length] = '\0';
    if (location_length >= 2 && location[0] == '/' && location[1] == '/') {
        size_t used = 0;
        if (!append_bytes(resolved, resolved_capacity, &used, scheme, scheme_length) ||
            !append_bytes(resolved, resolved_capacity, &used, location, location_length))
            return false;
        HTTP_URL checked;
        return HttpUrlParse(resolved, &checked);
    }

    char origin[HTTP_URL_HOST_CAP + 32];
    size_t origin_length = 0;
    const char* scheme_prefix = base_url.tls ? "https://" : "http://";
    size_t scheme_prefix_length = base_url.tls ? 8U : 7U;
    if (!append_bytes(origin, sizeof(origin), &origin_length,
                      scheme_prefix, scheme_prefix_length) ||
        !append_bytes(origin, sizeof(origin), &origin_length,
                      base_url.host, strlen(base_url.host))) return false;
    if ((base_url.tls && base_url.port != 443) ||
        (!base_url.tls && base_url.port != 80)) {
        if (!append_port(origin, sizeof(origin), &origin_length, base_url.port)) return false;
    }

    char combined[HTTP_URL_PATH_CAP * 2U];
    size_t combined_length = 0;
    if (location[0] == '/') {
        if (!append_bytes(combined, sizeof(combined), &combined_length,
                          location, location_length)) return false;
    } else {
        size_t base_path_length = strlen(base_url.path);
        size_t query = 0;
        while (query < base_path_length && base_url.path[query] != '?') query++;
        size_t directory_length = query;
        if (location[0] != '?') {
            while (directory_length > 1 && base_url.path[directory_length - 1] != '/')
                directory_length--;
        }
        if (!append_bytes(combined, sizeof(combined), &combined_length,
                          base_url.path, directory_length) ||
            !append_bytes(combined, sizeof(combined), &combined_length,
                          location, location_length)) return false;
    }

    char normalized[HTTP_URL_PATH_CAP * 2U];
    if (!normalize_path(combined, combined_length, normalized, sizeof(normalized))) return false;
    size_t used = 0;
    if (!append_bytes(resolved, resolved_capacity, &used, origin, origin_length) ||
        !append_bytes(resolved, resolved_capacity, &used, normalized, strlen(normalized)))
        return false;
    HTTP_URL checked;
    return HttpUrlParse(resolved, &checked);
}
