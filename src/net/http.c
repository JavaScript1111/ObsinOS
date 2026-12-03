#include "http.h"
#include "http_url.h"
#include "../include/drivers.h"
#include "../include/hal.h"
#include "../include/rtl.h"
#include "lwip/altcp.h"
#include "lwip/altcp_tcp.h"
#include "lwip/altcp_tls.h"
#include "lwip/apps/altcp_tls_mbedtls_opts.h"
#include "lwip/dns.h"
#include "lwip/ip4_addr.h"
#include "mbedtls/ssl.h"

#define HTTP_RESPONSE_CAP (64 * 1024)
#define HTTP_HOST_CAP     128
#define HTTP_PATH_CAP     384

typedef struct {
    bool active;
    bool tls;
    bool truncated;
    uint32_t generation;
    uint16_t port;
    struct altcp_pcb* pcb;
    NET_HTTP_CALLBACK callback;
    void* user_data;
    char host[HTTP_HOST_CAP];
    char path[HTTP_PATH_CAP];
    char response[HTTP_RESPONSE_CAP];
    size_t response_length;
} HTTP_REQUEST;

extern const uint8_t g_https_ca_bundle[];
extern const size_t g_https_ca_bundle_size;

static HTTP_REQUEST g_http;
static uint32_t g_http_generation;
static struct altcp_tls_config* g_tls_config;

static struct altcp_tls_config* http_tls_config(void) {
    if (!HalClockIsValid()) {
        HalPrintf("[TLS] Refusing HTTPS: RTC date/time is invalid or untrusted.\n");
        return NULL;
    }
    if (!g_tls_config) {
        g_tls_config = altcp_tls_create_config_client(g_https_ca_bundle,
                                                       g_https_ca_bundle_size);
        if (!g_tls_config) {
            HalPrintf("[TLS] TLS setup failed (RDRAND unavailable, memory exhausted, or CA parse error).\n");
        }
    }
    return g_tls_config;
}

static void http_finish(int result) {
    NET_HTTP_CALLBACK callback = g_http.callback;
    void* user_data = g_http.user_data;
    g_http.active = false;
    g_http.pcb = NULL;
    g_http.callback = NULL;
    g_http.user_data = NULL;
    if (callback) callback(result, g_http.response, g_http.response_length, user_data);
}

static void http_detach_pcb(struct altcp_pcb* pcb) {
    altcp_arg(pcb, NULL);
    altcp_recv(pcb, NULL);
    altcp_err(pcb, NULL);
    altcp_sent(pcb, NULL);
}

static void http_close_pcb(void) {
    if (!g_http.pcb) return;
    struct altcp_pcb* pcb = g_http.pcb;
    g_http.pcb = NULL;
    http_detach_pcb(pcb);
    if (altcp_close(pcb) != ERR_OK) altcp_abort(pcb);
}

static void http_fail(int result, bool abort_pcb) {
    if (g_http.pcb) {
        struct altcp_pcb* pcb = g_http.pcb;
        g_http.pcb = NULL;
        http_detach_pcb(pcb);
        if (abort_pcb) altcp_abort(pcb);
        else (void)altcp_close(pcb);
    }
    http_finish(result);
}

static err_t http_recv(void* arg, struct altcp_pcb* pcb, struct pbuf* packet, err_t err) {
    UNUSED(arg);
    if (!g_http.active) {
        if (packet) pbuf_free(packet);
        return ERR_ABRT;
    }
    if (err != ERR_OK) {
        if (packet) pbuf_free(packet);
        http_fail((int)err, true);
        return ERR_ABRT;
    }
    if (!packet) {
        http_close_pcb();
        http_finish(g_http.truncated ? NET_HTTP_RESULT_TRUNCATED : 0);
        return ERR_OK;
    }

    altcp_recved(pcb, packet->tot_len);
    if (!g_http.truncated) {
        size_t remaining = HTTP_RESPONSE_CAP - 1 - g_http.response_length;
        size_t take = packet->tot_len < remaining ? packet->tot_len : remaining;
        if (take != 0) {
            u16_t copied = pbuf_copy_partial(packet,
                g_http.response + g_http.response_length, (u16_t)take, 0);
            g_http.response_length += copied;
            if (copied != take) g_http.truncated = true;
            g_http.response[g_http.response_length] = '\0';
        }
        if ((size_t)packet->tot_len > take ||
            g_http.response_length >= HTTP_RESPONSE_CAP - 1) g_http.truncated = true;
    }
    pbuf_free(packet);
    return ERR_OK;
}

static void http_err(void* arg, err_t err) {
    UNUSED(arg);
    g_http.pcb = NULL; /* lwIP has already freed the PCB. */
    if (g_http.active) http_finish((int)err);
}

static err_t http_connected(void* arg, struct altcp_pcb* pcb, err_t err) {
    UNUSED(arg);
    if (!g_http.active) return ERR_ABRT;
    if (err != ERR_OK) {
        if (g_http.tls && pcb) {
            mbedtls_ssl_context* tls_context = (mbedtls_ssl_context*)altcp_tls_context(pcb);
            uint32_t verify_flags = tls_context ? mbedtls_ssl_get_verify_result(tls_context) : 0;
            HalPrintf("[TLS] HTTPS handshake/verification failed for %s: err=%d verify=0x%x\n",
                      g_http.host, err, verify_flags);
        }
        http_fail((int)err, false);
        return ERR_OK;
    }
    if (g_http.tls) HalPrintf("[TLS] Verified HTTPS peer: %s\n", g_http.host);

    char request[HTTP_HOST_CAP + HTTP_PATH_CAP + 160];
    int length;
    if (g_http.port == (g_http.tls ? 443 : 80)) {
        length = snprintf(request, sizeof(request),
            "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: ObsinOS/0.1\r\nConnection: close\r\n\r\n",
            g_http.path, g_http.host);
    } else {
        length = snprintf(request, sizeof(request),
            "GET %s HTTP/1.0\r\nHost: %s:%u\r\nUser-Agent: ObsinOS/0.1\r\nConnection: close\r\n\r\n",
            g_http.path, g_http.host, g_http.port);
    }
    if (length <= 0 || (size_t)length >= sizeof(request) ||
        altcp_write(pcb, request, (u16_t)length, TCP_WRITE_FLAG_COPY) != ERR_OK ||
        altcp_output(pcb) != ERR_OK) {
        http_fail(ERR_BUF, true);
        return ERR_ABRT;
    }
    return ERR_OK;
}

static void http_connect_ip(const ip_addr_t* address) {
    if (!g_http.active || !address) return;
    struct altcp_pcb* pcb;
    if (g_http.tls) {
        pcb = altcp_tls_new(g_tls_config, IPADDR_TYPE_V4);
        if (!pcb) {
            http_fail(ERR_MEM, false);
            return;
        }
        mbedtls_ssl_context* tls_context = (mbedtls_ssl_context*)altcp_tls_context(pcb);
        if (!tls_context || mbedtls_ssl_set_hostname(tls_context, g_http.host) != 0) {
            altcp_abort(pcb);
            http_fail(ERR_VAL, false);
            return;
        }
    } else {
        pcb = altcp_tcp_new_ip_type(IPADDR_TYPE_V4);
        if (!pcb) {
            http_fail(ERR_MEM, false);
            return;
        }
    }
    g_http.pcb = pcb;
    altcp_arg(pcb, &g_http);
    altcp_recv(pcb, http_recv);
    altcp_err(pcb, http_err);
    altcp_sent(pcb, NULL);
    err_t err = altcp_connect(pcb, address, g_http.port, http_connected);
    if (err != ERR_OK) http_fail((int)err, true);
}

static void http_dns_found(const char* name, const ip_addr_t* address, void* arg) {
    UNUSED(name);
    uint32_t generation = (uint32_t)(uintptr_t)arg;
    if (!g_http.active || generation != g_http.generation) return;
    if (!address || !IP_IS_V4(address)) {
        http_fail(ERR_VAL, false);
        return;
    }
    http_connect_ip(address);
}

bool NetHttpGet(const char* url, NET_HTTP_CALLBACK callback, void* user_data) {
    if (g_http.active || !callback || !NetHasDhcpLease()) return false;
    memset(&g_http, 0, sizeof(g_http));
    g_http.generation = ++g_http_generation;
    HTTP_URL parsed_url;
    if (!HttpUrlParse(url, &parsed_url)) return false;
    g_http.tls = parsed_url.tls;
    g_http.port = parsed_url.port;
    memcpy(g_http.host, parsed_url.host, sizeof(g_http.host));
    memcpy(g_http.path, parsed_url.path, sizeof(g_http.path));
    if (g_http.tls && !http_tls_config()) return false;
    ip4_addr_t numeric;
    bool numeric_host = ip4addr_aton(g_http.host, &numeric) != 0;
    if (g_http.tls && numeric_host) {
        HalPrintf("[TLS] Refusing HTTPS to an IP literal; this build verifies DNS hostnames only.\n");
        return false;
    }
    g_http.active = true;
    g_http.callback = callback;
    g_http.user_data = user_data;

    if (numeric_host) {
        ip_addr_t address;
        ip_addr_copy_from_ip4(address, numeric);
        http_connect_ip(&address);
        return true;
    }
    ip_addr_t address;
    ip_addr_set_zero_ip4(&address);
    err_t err = dns_gethostbyname(g_http.host, &address, http_dns_found,
                                  (void*)(uintptr_t)g_http.generation);
    if (err == ERR_OK) {
        http_connect_ip(&address);
    } else if (err != ERR_INPROGRESS) {
        http_fail((int)err, false);
    }
    return true;
}

void NetHttpCancel(void* user_data) {
    if (!g_http.active || g_http.user_data != user_data) return;
    g_http.callback = NULL;
    g_http.active = false;
    if (g_http.pcb) {
        struct altcp_pcb* pcb = g_http.pcb;
        g_http.pcb = NULL;
        http_detach_pcb(pcb);
        altcp_abort(pcb);
    }
}
