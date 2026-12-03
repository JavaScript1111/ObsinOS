#include "../include/gui.h"
#include "../include/mm.h"
#include "../include/rtl.h"
#include "../net/http.h"
#include "../net/http_response.h"
#include "../net/http_url.h"

#define BROWSER_IMAGE_URL_CAP 512
#define BROWSER_URL_CAP 512
#define BROWSER_MAX_REDIRECTS 5U
#define BROWSER_PNG_MAX_BYTES (60 * 1024)
#define BROWSER_PNG_MAX_PIXELS 65536U

static lv_obj_t* g_browser_url;
static lv_obj_t* g_browser_status;
static lv_obj_t* g_browser_page;
static lv_obj_t* g_browser_image;
static char g_browser_text[4096];
static uint8_t g_browser_decoded_body[64 * 1024];
static char g_browser_current_url[BROWSER_URL_CAP];
static unsigned g_browser_redirect_count;
static char g_browser_image_url[BROWSER_IMAGE_URL_CAP];
static uint8_t* g_browser_png_bytes;
static lv_img_dsc_t g_browser_png;

static bool browser_is_name_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '-';
}

static bool browser_is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f';
}

static void browser_append(char c, size_t* used) {
    if (*used + 1 >= sizeof(g_browser_text)) return;
    g_browser_text[(*used)++] = c;
    g_browser_text[*used] = '\0';
}

static void browser_html_to_text(const char* html, size_t length) {
    size_t used = 0;
    bool in_tag = false;
    bool in_script = false;
    bool in_style = false;
    memset(g_browser_text, 0, sizeof(g_browser_text));
    for (size_t i = 0; i < length && used + 8 < sizeof(g_browser_text);) {
        if (html[i] == '<') {
            if (i + 7 <= length && strncasecmp(html + i, "<script", 7) == 0) in_script = true;
            if (i + 8 <= length && strncasecmp(html + i, "</script", 8) == 0) in_script = false;
            if (i + 6 <= length && strncasecmp(html + i, "<style", 6) == 0) in_style = true;
            if (i + 7 <= length && strncasecmp(html + i, "</style", 7) == 0) in_style = false;
            if (!in_script && !in_style && i + 2 < length && html[i + 1] == '/') {
                char c = (char)toupper((unsigned char)html[i + 2]);
                if ((c == 'P' || c == 'D' || c == 'L' || c == 'H' || c == 'B') &&
                    (used == 0 || g_browser_text[used - 1] != '\n')) browser_append('\n', &used);
            }
            in_tag = true;
            i++;
            continue;
        }
        if (in_tag) {
            if (html[i] == '>') in_tag = false;
            i++;
            continue;
        }
        if (in_script || in_style) { i++; continue; }
        if (html[i] == '&') {
            if (i + 5 <= length && strncmp(html + i, "&amp;", 5) == 0) {
                browser_append('&', &used); i += 5; continue;
            }
            if (i + 4 <= length && strncmp(html + i, "&lt;", 4) == 0) {
                browser_append('<', &used); i += 4; continue;
            }
            if (i + 4 <= length && strncmp(html + i, "&gt;", 4) == 0) {
                browser_append('>', &used); i += 4; continue;
            }
            if (i + 6 <= length && strncmp(html + i, "&nbsp;", 6) == 0) {
                browser_append(' ', &used); i += 6; continue;
            }
            if (i + 6 <= length && strncmp(html + i, "&quot;", 6) == 0) {
                browser_append('"', &used); i += 6; continue;
            }
        }
        char c = html[i++];
        if (c == '\r') continue;
        if (c == '\n' || c == '\t') c = ' ';
        browser_append(c, &used);
    }
    if (used == 0) strcpy(g_browser_text, "(The HTTP response contained no readable HTML text.)");
}

/* First-image MVP: only an absolute HTTP(S) URL in a quoted src attribute. */
static bool browser_find_image(const char* html, size_t length) {
    static const char http_prefix[] = "http://";
    static const char https_prefix[] = "https://";
    g_browser_image_url[0] = '\0';
    for (size_t i = 0; i + 4 < length; i++) {
        if (html[i] != '<' || strncasecmp(html + i, "<img", 4) != 0) continue;
        size_t end = i + 4;
        while (end < length && html[end] != '>') end++;
        if (end == length) return false;
        for (size_t p = i + 4; p + 3 < end; p++) {
            if (strncasecmp(html + p, "src", 3) != 0) continue;
            if (p > i + 4 && browser_is_name_char(html[p - 1])) continue;
            size_t value = p + 3;
            while (value < end && browser_is_space(html[value])) value++;
            if (value >= end || html[value++] != '=') continue;
            while (value < end && browser_is_space(html[value])) value++;
            if (value >= end || (html[value] != '\'' && html[value] != '"')) continue;
            char quote = html[value++];
            size_t start = value;
            while (value < end && html[value] != quote) value++;
            size_t url_len = value - start;
            bool absolute_http = url_len > sizeof(http_prefix) - 1 &&
                strncasecmp(html + start, http_prefix, sizeof(http_prefix) - 1) == 0;
            bool absolute_https = url_len > sizeof(https_prefix) - 1 &&
                strncasecmp(html + start, https_prefix, sizeof(https_prefix) - 1) == 0;
            if (value == end || (!absolute_http && !absolute_https) ||
                url_len >= sizeof(g_browser_image_url)) return false;
            memcpy(g_browser_image_url, html + start, url_len);
            g_browser_image_url[url_len] = '\0';
            return true;
        }
        i = end;
    }
    return false;
}

static void browser_clear_image(void) {
    if (g_browser_image) {
        lv_img_set_src(g_browser_image, NULL);
        lv_obj_add_flag(g_browser_image, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_browser_png_bytes) ExFreePool(g_browser_png_bytes);
    g_browser_png_bytes = NULL;
    memset(&g_browser_png, 0, sizeof(g_browser_png));
    if (g_browser_page) lv_obj_set_y(g_browser_page, 0);
}

static uint32_t browser_read_be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void browser_image_done(int result, const char* response,
                               size_t response_length, void* user_data) {
    if (!g_browser_page || user_data != g_browser_page) return;
    HTTP_RESPONSE_VIEW parsed;
    static const uint8_t png_magic[] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    HTTP_RESPONSE_PARSE_RESULT parse_result = HttpResponseParse(
        (const uint8_t*)response, response_length, g_browser_decoded_body,
        sizeof(g_browser_decoded_body), &parsed);
    if (result != 0 || parse_result != HTTP_RESPONSE_OK ||
        parsed.status_code < 200 || parsed.status_code >= 300) {
        if (g_browser_status) {
            if (result == NET_HTTP_RESULT_TRUNCATED)
                lv_label_set_text(g_browser_status, "Page loaded; image response exceeded the network buffer and was rejected.");
            else
                lv_label_set_text_fmt(g_browser_status,
                    "Page loaded; image response failed (network %d, parser %d, HTTP %u).",
                    result, (int)parse_result, parsed.status_code);
        }
        return;
    }
    const uint8_t* body = parsed.body;
    size_t body_length = parsed.body_length;
    if (body_length < 24 || body_length > BROWSER_PNG_MAX_BYTES ||
        memcmp(body, png_magic, sizeof(png_magic)) != 0) {
        if (g_browser_status) lv_label_set_text(g_browser_status,
            "Page loaded; first image is not a small PNG (max 60 KiB).");
        return;
    }
    uint32_t width = browser_read_be32(body + 16);
    uint32_t height = browser_read_be32(body + 20);
    if (width == 0 || height == 0 || width > 4096 || height > 4096 ||
        width * (uint64_t)height > BROWSER_PNG_MAX_PIXELS) {
        if (g_browser_status) lv_label_set_text(g_browser_status,
            "Page loaded; PNG dimensions exceed the safe 65,536-pixel limit.");
        return;
    }

    g_browser_png_bytes = (uint8_t*)ExAllocatePool(body_length);
    if (!g_browser_png_bytes) {
        if (g_browser_status) lv_label_set_text(g_browser_status, "Page loaded; not enough memory for PNG.");
        return;
    }
    memcpy(g_browser_png_bytes, body, body_length);
    g_browser_png.data_size = (uint32_t)body_length;
    g_browser_png.data = g_browser_png_bytes;
    /* Zero cf/w/h makes LVGL's PNG decoder read its dimensions from IHDR. */
    lv_img_set_src(g_browser_image, &g_browser_png);
    uint32_t zoom = 256;
    if (width > 220) zoom = (220U * 256U) / width;
    if (height * (uint64_t)zoom > 120U * 256U) zoom = (120U * 256U) / height;
    if (zoom == 0) zoom = 1;
    lv_img_set_zoom(g_browser_image, (uint16_t)zoom);
    lv_obj_align(g_browser_image, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_clear_flag(g_browser_image, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_y(g_browser_page, 130);
    if (g_browser_status) lv_label_set_text(g_browser_status,
        "Page + first PNG shown. HTTPS certificate verification is enabled; no CSS or JavaScript.");
}

static void browser_http_done(int result, const char* response,
                              size_t response_length, void* user_data) {
    if (!g_browser_page || user_data != g_browser_page) return;
    if (result != 0) {
        if (g_browser_status) {
            if (result == NET_HTTP_RESULT_TRUNCATED)
                lv_label_set_text(g_browser_status, "Response is too large for the current 64 KiB network buffer; it was not treated as a successful page.");
            else
                lv_label_set_text_fmt(g_browser_status,
                    "Network error (%d). Check the e1000 link and DHCP lease.", result);
        }
        return;
    }
    HTTP_RESPONSE_VIEW parsed;
    HTTP_RESPONSE_PARSE_RESULT parse_result = HttpResponseParse(
        (const uint8_t*)response, response_length, g_browser_decoded_body,
        sizeof(g_browser_decoded_body), &parsed);
    if (parse_result != HTTP_RESPONSE_OK) {
        if (g_browser_status) lv_label_set_text_fmt(g_browser_status,
            "Invalid or incomplete HTTP response (parser %d).", (int)parse_result);
        return;
    }
    unsigned http_status = parsed.status_code;
    if (http_status == 301 || http_status == 302 || http_status == 303 ||
        http_status == 307 || http_status == 308) {
        char location[BROWSER_URL_CAP];
        char next_url[BROWSER_URL_CAP];
        HTTP_URL source_url, target_url;
        if (g_browser_redirect_count >= BROWSER_MAX_REDIRECTS ||
            !HttpResponseGetHeader((const uint8_t*)response, response_length,
                                   "Location", location, sizeof(location)) ||
            !HttpUrlResolve(g_browser_current_url, location, next_url,
                            sizeof(next_url)) ||
            !HttpUrlParse(g_browser_current_url, &source_url) ||
            !HttpUrlParse(next_url, &target_url) ||
            (source_url.tls && !target_url.tls)) {
            if (g_browser_status) lv_label_set_text(g_browser_status,
                "Redirect rejected: missing/invalid Location, too many hops, or HTTPS downgrade.");
            return;
        }
        memcpy(g_browser_current_url, next_url, strlen(next_url) + 1U);
        g_browser_redirect_count++;
        if (g_browser_status) lv_label_set_text_fmt(g_browser_status,
            "Following redirect %u/%u...", g_browser_redirect_count,
            BROWSER_MAX_REDIRECTS);
        if (!NetHttpGet(g_browser_current_url, browser_http_done, g_browser_page) &&
            g_browser_status) lv_label_set_text(g_browser_status,
                "Redirect target could not be requested (network busy or HTTPS prerequisites unavailable).");
        return;
    }

    const uint8_t* body = parsed.body;
    size_t body_length = parsed.body_length;
    browser_html_to_text((const char*)body, body_length);
    if (g_browser_page) lv_label_set_text(g_browser_page, g_browser_text);

    if (http_status >= 200 && http_status < 300 && browser_find_image((const char*)body, body_length)) {
        if (g_browser_status) lv_label_set_text(g_browser_status, "Page loaded; fetching first absolute HTTP(S) PNG...");
        if (NetHttpGet(g_browser_image_url, browser_image_done, g_browser_page)) return;
        if (g_browser_status) lv_label_set_text(g_browser_status,
            "Page loaded; image request could not start (TLS prerequisites may be unavailable).");
        return;
    }
    if (g_browser_status) lv_label_set_text_fmt(g_browser_status,
        "HTTP %u | Basic text view. HTTPS verifies certificates; CSS and JavaScript are not supported.", http_status);
}

static void browser_go_cb(lv_event_t* event) {
    UNUSED(event);
    if (!g_browser_url || !g_browser_page || !g_browser_status) return;
    browser_clear_image();
    const char* url = lv_textarea_get_text(g_browser_url);
    size_t url_length = 0;
    while (url[url_length] && url_length < sizeof(g_browser_current_url) - 1U)
        url_length++;
    if (url[url_length] != '\0') {
        lv_label_set_text(g_browser_status, "URL exceeds the 511-character browser limit.");
        return;
    }
    memcpy(g_browser_current_url, url, url_length + 1U);
    g_browser_redirect_count = 0;
    lv_label_set_text(g_browser_page, "Loading page...");
    if (strncasecmp(url, "https://", 8) == 0)
        lv_label_set_text(g_browser_status, "Connecting over TLS; verifying certificate chain and hostname...");
    else
        lv_label_set_text(g_browser_status, "Connecting over plain HTTP (not encrypted)...");
    if (!NetHttpGet(g_browser_current_url, browser_http_done, g_browser_page)) {
        lv_label_set_text(g_browser_status,
            "Request not started. Requires DHCP, a valid HTTP(S) URL, trusted ISRG X1/X2 chain, valid RTC, and RDRAND for HTTPS.");
    }
}

void AppBrowserOnClosed(void) {
    NetHttpCancel(g_browser_page);
    browser_clear_image();
    g_browser_url = NULL;
    g_browser_status = NULL;
    g_browser_page = NULL;
    g_browser_image = NULL;
    g_browser_image_url[0] = '\0';
    g_browser_current_url[0] = '\0';
    g_browser_redirect_count = 0;
}

void AppOpenBrowser(void) {
    lv_obj_t* content = GuiCreateWindowFrame(APP_BROWSER, "Browser (HTTP/HTTPS preview)",
                                              48, 36, 700, 460);
    if (!content) return;
    const OBSIN_PALETTE* palette = GuiGetPalette();

    g_browser_url = lv_textarea_create(content);
    lv_obj_set_pos(g_browser_url, 0, 0);
    lv_obj_set_size(g_browser_url, 530, 34);
    lv_textarea_set_one_line(g_browser_url, true);
    lv_textarea_set_max_length(g_browser_url, BROWSER_URL_CAP - 1U);
    lv_textarea_set_text(g_browser_url, "https://letsencrypt.org/");
    lv_obj_set_style_bg_color(g_browser_url, lv_color_hex(palette->surface_2), 0);
    lv_obj_set_style_text_color(g_browser_url, lv_color_hex(palette->text), 0);

    lv_obj_t* go = GuiCreateButton(content);
    lv_obj_set_pos(go, 538, 0);
    lv_obj_set_size(go, 82, 34);
    lv_obj_set_style_bg_color(go, lv_color_hex(palette->accent), 0);
    lv_obj_add_event_cb(go, browser_go_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t* go_label = lv_label_create(go);
    lv_label_set_text(go_label, "Go");
    lv_obj_center(go_label);

    g_browser_status = lv_label_create(content);
    lv_obj_set_pos(g_browser_status, 0, 40);
    lv_obj_set_width(g_browser_status, 660);
    lv_obj_set_style_text_color(g_browser_status, lv_color_hex(palette->text_dim), 0);
    lv_label_set_text(g_browser_status,
        "Enter a URL and press Go. Network currently requires QEMU e1000 NAT; this does not use AX200 Wi-Fi. HTTPS needs a valid RTC and CPU RDRAND.");

    lv_obj_t* page_box = lv_obj_create(content);
    lv_obj_set_pos(page_box, 0, 64);
    lv_obj_set_size(page_box, 660, 352);
    lv_obj_set_style_bg_color(page_box, lv_color_hex(palette->surface_2), 0);
    lv_obj_set_style_border_width(page_box, 0, 0);
    lv_obj_set_style_pad_all(page_box, 10, 0);
    lv_obj_set_scroll_dir(page_box, LV_DIR_VER);

    g_browser_image = lv_img_create(page_box);
    lv_obj_add_flag(g_browser_image, LV_OBJ_FLAG_HIDDEN);
    g_browser_page = lv_label_create(page_box);
    lv_obj_set_width(g_browser_page, 636);
    lv_label_set_long_mode(g_browser_page, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(g_browser_page, lv_color_hex(palette->text), 0);
    lv_label_set_text(g_browser_page,
        "Minimal HTTP(S) text browser. HTTPS verifies the hostname and chains to bundled ISRG Root X1/X2 only. It can show the first small PNG. CSS and JavaScript are not supported.");
    GuiFocusObject(g_browser_url);
}
