#include "../include/drivers.h"
#include "../include/hal.h"
#include "../include/rtl.h"
#include "http.h"
#include "http_response.h"
#include "lwip/init.h"
#include "lwip/dhcp.h"
#include "lwip/etharp.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/timeouts.h"
#include "netif/ethernet.h"

#define NET_FRAME_CAP 2048
#define NET_TEST_RESPONSE_CAP (64 * 1024)

static struct netif g_netif;
static bool g_lwip_initialized;
static bool g_netif_ready;
static uint8_t g_rx_frame[NET_FRAME_CAP];
static uint8_t g_tx_frame[NET_FRAME_CAP];
static bool g_nettest_enabled;
static bool g_nettest_started;
static bool g_nettest_finished;
static uint64_t g_nettest_deadline;
static uint8_t g_nettest_scratch[NET_TEST_RESPONSE_CAP];
static uint8_t g_nettest_cancel_token;

static err_t e1000_link_output(struct netif* netif, struct pbuf* packet) {
    UNUSED(netif);
    if (!packet || packet->tot_len < 14 || packet->tot_len > sizeof(g_tx_frame))
        return ERR_BUF;
    uint16_t length = pbuf_copy_partial(packet, g_tx_frame, packet->tot_len, 0);
    if (length != packet->tot_len || !DrvNetSendFrame(g_tx_frame, length))
        return ERR_IF;
    return ERR_OK;
}

static err_t e1000_netif_init(struct netif* netif) {
    uint8_t mac[6];
    if (!DrvNetGetMac(mac)) return ERR_IF;
    netif->name[0] = 'e';
    netif->name[1] = '0';
    netif->hwaddr_len = ETH_HWADDR_LEN;
    memcpy(netif->hwaddr, mac, ETH_HWADDR_LEN);
    netif->mtu = 1500;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_LINK_UP;
    netif->output = etharp_output;
    netif->linkoutput = e1000_link_output;
#if LWIP_NETIF_HOSTNAME
    netif->hostname = "obsinos";
#endif
    return ERR_OK;
}

static void nettest_finish(bool success, unsigned status, int error) {
    g_nettest_finished = true;
    if (success) {
        HalPrintf("[NETTEST] PASS: DHCP, DNS, TCP and certificate-verified HTTPS completed (HTTP %u).\n", status);
        HalOutPort32(0xF4, 0x10); /* QEMU isa-debug-exit: success status 33. */
    } else {
        HalPrintf("[NETTEST] FAIL: Internet path did not pass (error=%d, HTTP=%u).\n", error, status);
        HalOutPort32(0xF4, 0x11); /* QEMU isa-debug-exit: failure status 35. */
    }
}

static void nettest_http_done(int result, const char* response,
                              size_t response_length, void* user_data) {
    UNUSED(user_data);
    HTTP_RESPONSE_VIEW view;
    HTTP_RESPONSE_PARSE_RESULT parsed = response ? HttpResponseParse(
        (const uint8_t*)response, response_length, g_nettest_scratch,
        sizeof(g_nettest_scratch), &view) : HTTP_RESPONSE_INVALID;
    bool success = result == 0 && parsed == HTTP_RESPONSE_OK &&
                   view.status_code >= 200 && view.status_code < 600;
    nettest_finish(success, parsed == HTTP_RESPONSE_OK ? view.status_code : 0,
                   result != 0 ? result : (int)parsed);
}

void NetInternetSelfTestEnable(void) {
    g_nettest_enabled = true;
    g_nettest_started = false;
    g_nettest_finished = false;
    g_nettest_deadline = HalGetTickCount() + 90000ULL;
    HalPrintf("[NETTEST] Enabled by boot module; waiting for DHCP then verified HTTPS.\n");
}

static void netif_status_changed(struct netif* netif) {
    if (ip4_addr_isany_val(netif->ip_addr)) {
        HalPrintf("[NET] DHCP lease not assigned.\n");
        return;
    }
    HalPrintf("[NET] DHCP lease: %u.%u.%u.%u\n",
              ip4_addr1(&netif->ip_addr), ip4_addr2(&netif->ip_addr),
              ip4_addr3(&netif->ip_addr), ip4_addr4(&netif->ip_addr));
}

void NetInit(void) {
    g_netif_ready = false;
    g_lwip_initialized = false;
    lwip_init();
    g_lwip_initialized = true;
    if (!DrvNetIsReady()) {
        HalPrintf("[NET] No e1000 adapter; lwIP remains available for a Wi-Fi netif.\n");
        return;
    }

    ip4_addr_t ip, mask, gateway;
    IP4_ADDR(&ip, 0, 0, 0, 0);
    IP4_ADDR(&mask, 0, 0, 0, 0);
    IP4_ADDR(&gateway, 0, 0, 0, 0);
    if (!netif_add(&g_netif, &ip, &mask, &gateway, NULL,
                   e1000_netif_init, ethernet_input)) {
        HalPrintf("[NET] lwIP could not create e1000 network interface.\n");
        return;
    }
    g_netif_ready = true;
    netif_set_default(&g_netif);
    netif_set_status_callback(&g_netif, netif_status_changed);
    netif_set_up(&g_netif);
    netif_set_link_up(&g_netif);

    err_t result = dhcp_start(&g_netif);
    if (result != ERR_OK) {
        HalPrintf("[NET] DHCP start failed: %d\n", result);
        return;
    }
    HalPrintf("[NET] lwIP started on QEMU e1000; requesting DHCP lease.\n");
}

void NetPoll(void) {
    if (g_netif_ready) {
        uint16_t length = 0;
        while (DrvNetReceiveFrame(g_rx_frame, sizeof(g_rx_frame), &length)) {
            struct pbuf* packet = pbuf_alloc(PBUF_RAW, length, PBUF_POOL);
            if (!packet) continue;
            if (pbuf_take(packet, g_rx_frame, length) != ERR_OK ||
                g_netif.input(packet, &g_netif) != ERR_OK) {
                pbuf_free(packet);
            }
        }
    }
    if (g_lwip_initialized) sys_check_timeouts();

    if (!g_nettest_enabled || g_nettest_finished) return;
    if (HalGetTickCount() >= g_nettest_deadline) {
        if (g_nettest_started) NetHttpCancel(&g_nettest_cancel_token);
        nettest_finish(false, 0, -1);
        return;
    }
    if (!g_nettest_started && NetHasDhcpLease()) {
        g_nettest_started = true;
        HalPrintf("[NETTEST] DHCP lease acquired; requesting verified HTTPS from letsencrypt.org.\n");
        if (!NetHttpGet("https://letsencrypt.org/", nettest_http_done,
                        &g_nettest_cancel_token))
            nettest_finish(false, 0, -2);
    }
}

bool NetHasDhcpLease(void) {
    /* Prefer lwIP's selected default route, which may be the secured Wi-Fi
     * netif rather than the wired e1000 interface. */
    return netif_default && dhcp_supplied_address(netif_default);
}

bool NetGetIpv4(uint8_t address[4]) {
    if (!address || !NetHasDhcpLease() || !netif_default) return false;
    address[0] = ip4_addr1(&netif_default->ip_addr);
    address[1] = ip4_addr2(&netif_default->ip_addr);
    address[2] = ip4_addr3(&netif_default->ip_addr);
    address[3] = ip4_addr4(&netif_default->ip_addr);
    return true;
}
