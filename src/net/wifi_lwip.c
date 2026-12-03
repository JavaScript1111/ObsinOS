#include "../include/wifi_lwip.h"
#include "../include/wifi_netif.h"
#include "../include/rtl.h"
#include "lwip/etharp.h"
#include "lwip/pbuf.h"
#include "netif/ethernet.h"

#define WIFI_RX_FRAME_MAX 2048U
#define WIFI_ETH_FRAME_MAX (WIFI_ETHERNET_HEADER_LEN + WIFI_ETHERNET_MTU)
#define WIFI_TX_FRAME_MAX (WIFI_ETH_FRAME_MAX + 34U)
#define WIFI_RX_MPDU_MAX (WIFI_80211_MAC_HEADER_MAX + WIFI_ETHERNET_MTU + 34U)
#define WIFI_PN_MAX ((1ULL << 48) - 1ULL)

static uint8_t g_wifi_eth_tx[WIFI_ETH_FRAME_MAX];
static uint8_t g_wifi_80211_tx[WIFI_TX_FRAME_MAX];
static uint8_t g_wifi_ccmp_tx[WIFI_TX_FRAME_MAX];
static uint8_t g_wifi_rx_plain[WIFI_ETHERNET_MTU + 64U];
static uint8_t g_wifi_rx_mpdu[WIFI_RX_MPDU_MAX];
static uint8_t g_wifi_eth_rx[WIFI_ETH_FRAME_MAX];

static uint16_t wifi_read_le16(const uint8_t* value) {
    return (uint16_t)value[0] | ((uint16_t)value[1] << 8);
}

static size_t wifi_receive_header_len(const uint8_t* frame, size_t length,
                                      uint8_t* tid) {
    if (tid) *tid = 0;
    if (!frame || length < 24) return 0;
    uint16_t fc = wifi_read_le16(frame);
    bool qos = (fc & 0x0080U) != 0;
    size_t header_len = 24U + (qos ? 2U : 0U) +
                        ((qos && (fc & 0x8000U)) ? 4U : 0U);
    if (header_len > length || header_len > WIFI_80211_MAC_HEADER_MAX) return 0;
    if (qos && tid) *tid = frame[24] & 0x0fU;
    return header_len;
}

static err_t wifi_link_output(struct netif* netif, struct pbuf* packet) {
    WIFI_LWIP_INTERFACE* iface = netif ? (WIFI_LWIP_INTERFACE*)netif->state : NULL;
    if (!iface || !iface->associated || !iface->keys_ready || !packet ||
        packet->tot_len < WIFI_ETHERNET_HEADER_LEN ||
        packet->tot_len > sizeof(g_wifi_eth_tx)) return ERR_IF;
    size_t eth_len = pbuf_copy_partial(packet, g_wifi_eth_tx, packet->tot_len, 0);
    if (eth_len != packet->tot_len) return ERR_BUF;
    size_t mac_frame_len = 0;
    if (!WifiEthernetTo80211(g_wifi_eth_tx, eth_len, iface->station_mac,
                             iface->bssid, g_wifi_80211_tx,
                             sizeof(g_wifi_80211_tx), &mac_frame_len) ||
        mac_frame_len < 24) return ERR_BUF;
    if (iface->tx_packet_number >= WIFI_PN_MAX) {
        WifiLwipClearKeys(iface);
        return ERR_IF;
    }
    uint64_t pn = ++iface->tx_packet_number; /* Never reuse PN, including TX errors. */
    size_t protected_len = 0;
    if (!Wpa2CcmpEncrypt(iface->pairwise_tk, g_wifi_80211_tx, 24,
                         g_wifi_80211_tx + 24, mac_frame_len - 24,
                         0, pn, g_wifi_ccmp_tx, sizeof(g_wifi_ccmp_tx),
                         &protected_len)) return ERR_IF;
    if (!iface->radio_tx(iface->radio_context, g_wifi_ccmp_tx, protected_len))
        return ERR_IF;
    return ERR_OK;
}

static err_t wifi_netif_init(struct netif* netif) {
    WIFI_LWIP_INTERFACE* iface = netif ? (WIFI_LWIP_INTERFACE*)netif->state : NULL;
    if (!iface || !iface->radio_tx) return ERR_IF;
    netif->name[0] = 'w';
    netif->name[1] = '0';
    netif->hwaddr_len = 6;
    memcpy(netif->hwaddr, iface->station_mac, 6);
    netif->mtu = WIFI_ETHERNET_MTU;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP;
    netif->output = etharp_output;
    netif->linkoutput = wifi_link_output;
#if LWIP_NETIF_HOSTNAME
    netif->hostname = "obsinos-wifi";
#endif
    return ERR_OK;
}

bool WifiLwipAdd(WIFI_LWIP_INTERFACE* iface, struct netif* netif,
                 const uint8_t station_mac[6], const uint8_t bssid[6],
                 WIFI_RADIO_TX_CALLBACK radio_tx, void* radio_context) {
    if (!iface || !netif || !station_mac || !bssid || !radio_tx) return false;
    memset(iface, 0, sizeof(*iface));
    iface->netif = netif;
    memcpy(iface->station_mac, station_mac, 6);
    memcpy(iface->bssid, bssid, 6);
    iface->radio_tx = radio_tx;
    iface->radio_context = radio_context;
    ip4_addr_t ip, mask, gateway;
    IP4_ADDR(&ip, 0, 0, 0, 0);
    IP4_ADDR(&mask, 0, 0, 0, 0);
    IP4_ADDR(&gateway, 0, 0, 0, 0);
    if (!netif_add(netif, &ip, &mask, &gateway, iface,
                   wifi_netif_init, ethernet_input)) {
        memset(iface, 0, sizeof(*iface));
        return false;
    }
    iface->initialized = true;
    netif_set_up(netif);
    netif_set_link_down(netif);
    return true;
}

bool WifiLwipInstallKeys(WIFI_LWIP_INTERFACE* iface,
                         const uint8_t temporal_key[16],
                         const uint8_t group_key[16], uint8_t group_key_id) {
    if (!iface || !iface->initialized || !temporal_key || !group_key ||
        group_key_id > 3) return false;
    memcpy(iface->pairwise_tk, temporal_key, 16);
    memcpy(iface->group_gtk, group_key, 16);
    iface->group_key_id = group_key_id;
    memset(iface->pairwise_replay, 0, sizeof(iface->pairwise_replay));
    memset(iface->group_replay, 0, sizeof(iface->group_replay));
    iface->tx_packet_number = 0;
    iface->keys_ready = true;
    return true;
}

bool WifiLwipInstallSupplicantKeys(WIFI_LWIP_INTERFACE* iface,
                                   const WPA2_SUPPLICANT* supplicant) {
    uint8_t temporal_key[16] = {0};
    uint8_t group_key[16] = {0};
    uint8_t group_key_id = 0;
    bool result = Wpa2SupplicantGetKeys(supplicant, temporal_key, group_key,
                                        &group_key_id) &&
                  WifiLwipInstallKeys(iface, temporal_key, group_key,
                                      group_key_id);
    memset(temporal_key, 0, sizeof(temporal_key));
    memset(group_key, 0, sizeof(group_key));
    group_key_id = 0;
    return result;
}

void WifiLwipSetAssociated(WIFI_LWIP_INTERFACE* iface, bool associated) {
    if (!iface || !iface->initialized || !iface->netif) return;
    iface->associated = associated && iface->keys_ready;
    if (iface->associated) netif_set_link_up(iface->netif);
    else netif_set_link_down(iface->netif);
}

bool WifiLwipInputFrame(WIFI_LWIP_INTERFACE* iface,
                        const uint8_t* frame, size_t frame_len) {
    if (!iface || !iface->initialized || !iface->associated || !iface->keys_ready ||
        !frame || frame_len > WIFI_RX_FRAME_MAX || frame_len < 24 + 8 + 8)
        return false;
    uint16_t fc = wifi_read_le16(frame);
    if ((fc & 0x000cU) != 0x0008U ||
        (fc & 0x0300U) != 0x0200U || (fc & 0x0400U) != 0 ||
        (frame[22] & 0x0fU) != 0 || (fc & 0x4000U) == 0 ||
        memcmp(frame + 10, iface->bssid, 6) != 0) return false;
    bool multicast = (frame[4] & 1U) != 0;
    if (!multicast && memcmp(frame + 4, iface->station_mac, 6) != 0) return false;
    uint8_t tid = 0;
    size_t header_len = wifi_receive_header_len(frame, frame_len, &tid);
    if (header_len == 0 || tid >= 16) return false;
    uint8_t key_id = 0;
    uint64_t packet_number = 0;
    size_t plain_len = 0;
    const uint8_t* key = multicast ? iface->group_gtk : iface->pairwise_tk;
    if (!Wpa2CcmpDecrypt(key, frame, frame_len, g_wifi_rx_plain,
                         sizeof(g_wifi_rx_plain), &plain_len, &key_id,
                         &packet_number)) return false;
    if ((multicast && key_id != iface->group_key_id) || (!multicast && key_id != 0)) {
        memset(g_wifi_rx_plain, 0, plain_len);
        return false;
    }
    WPA2_REPLAY_STATE* replay = multicast ? &iface->group_replay[tid]
                                          : &iface->pairwise_replay[tid];
    if (!Wpa2ReplayAccept(replay, packet_number)) {
        memset(g_wifi_rx_plain, 0, plain_len);
        return false;
    }
    if (header_len + plain_len > sizeof(g_wifi_rx_mpdu)) {
        memset(g_wifi_rx_plain, 0, plain_len);
        return false;
    }
    memcpy(g_wifi_rx_mpdu, frame, header_len);
    g_wifi_rx_mpdu[1] &= (uint8_t)~0x40U; /* Clear only after CCMP auth passed. */
    memcpy(g_wifi_rx_mpdu + header_len, g_wifi_rx_plain, plain_len);
    memset(g_wifi_rx_plain, 0, plain_len);

    size_t ethernet_len = 0;
    if (!Wifi80211ToEthernet(g_wifi_rx_mpdu, header_len + plain_len,
                             g_wifi_eth_rx, sizeof(g_wifi_eth_rx),
                             &ethernet_len)) return false;
    struct pbuf* packet = pbuf_alloc(PBUF_RAW, (u16_t)ethernet_len, PBUF_POOL);
    if (!packet) return false;
    if (pbuf_take(packet, g_wifi_eth_rx, (u16_t)ethernet_len) != ERR_OK ||
        iface->netif->input(packet, iface->netif) != ERR_OK) {
        pbuf_free(packet);
        return false;
    }
    return true;
}

void WifiLwipClearKeys(WIFI_LWIP_INTERFACE* iface) {
    if (!iface) return;
    iface->associated = false;
    iface->keys_ready = false;
    iface->tx_packet_number = 0;
    iface->group_key_id = 0;
    memset(iface->pairwise_tk, 0, sizeof(iface->pairwise_tk));
    memset(iface->group_gtk, 0, sizeof(iface->group_gtk));
    memset(iface->pairwise_replay, 0, sizeof(iface->pairwise_replay));
    memset(iface->group_replay, 0, sizeof(iface->group_replay));
    if (iface->netif) netif_set_link_down(iface->netif);
}
