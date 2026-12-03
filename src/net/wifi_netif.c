#include "../include/wifi_netif.h"
#include "../include/rtl.h"

#define WIFI_FC_TYPE_MASK 0x000cU
#define WIFI_FC_TYPE_DATA 0x0008U
#define WIFI_FC_TODS 0x0100U
#define WIFI_FC_FROMDS 0x0200U
#define WIFI_FC_QOS_SUBTYPE 0x0080U
#define WIFI_FC_ORDER 0x8000U
#define WIFI_FC_PROTECTED 0x4000U
#define WIFI_SNAP_LEN 8U

static uint16_t read_le16(const uint8_t* value) {
    return (uint16_t)value[0] | ((uint16_t)value[1] << 8);
}

static uint16_t read_be16(const uint8_t* value) {
    return (uint16_t)(((uint16_t)value[0] << 8) | value[1]);
}

static void write_le16(uint8_t* value, uint16_t number) {
    value[0] = (uint8_t)number;
    value[1] = (uint8_t)(number >> 8);
}

static bool wifi_header_size(const uint8_t* frame, size_t length, size_t* result) {
    if (!frame || !result || length < 24) return false;
    uint16_t fc = read_le16(frame);
    if ((fc & WIFI_FC_TYPE_MASK) != WIFI_FC_TYPE_DATA) return false;
    bool qos = (fc & WIFI_FC_QOS_SUBTYPE) != 0;
    bool addr4 = (fc & (WIFI_FC_TODS | WIFI_FC_FROMDS)) ==
                 (WIFI_FC_TODS | WIFI_FC_FROMDS);
    size_t header_len = 24 + (addr4 ? 6 : 0) + (qos ? 2 : 0) +
                        ((qos && (fc & WIFI_FC_ORDER)) ? 4 : 0);
    if (header_len > WIFI_80211_MAC_HEADER_MAX || length < header_len) return false;
    *result = header_len;
    return true;
}

bool Wifi80211ToEthernet(const uint8_t* frame, size_t frame_len,
                         uint8_t* ethernet, size_t ethernet_capacity,
                         size_t* ethernet_len) {
    if (ethernet_len) *ethernet_len = 0;
    if (!frame || !ethernet || !ethernet_len || frame_len < 24) return false;
    size_t header_len;
    if (!wifi_header_size(frame, frame_len, &header_len)) return false;
    uint16_t fc = read_le16(frame);
    /* The initial interface is an infrastructure station, not an AP/mesh. */
    if ((fc & (WIFI_FC_TODS | WIFI_FC_FROMDS)) != WIFI_FC_FROMDS ||
        (fc & WIFI_FC_PROTECTED) != 0 || (fc & 0x0400U) != 0 ||
        (frame[22] & 0x0fU) != 0) return false;
    if (frame_len < header_len + WIFI_SNAP_LEN) return false;
    const uint8_t* snap = frame + header_len;
    if (snap[0] != 0xaa || snap[1] != 0xaa || snap[2] != 0x03 ||
        snap[3] != 0x00 || snap[4] != 0x00 || snap[5] != 0x00) return false;
    uint16_t ether_type = read_be16(snap + 6);
    if (ether_type < 0x0600) return false;
    size_t payload_len = frame_len - header_len - WIFI_SNAP_LEN;
    if (payload_len > WIFI_ETHERNET_MTU ||
        payload_len > SIZE_MAX - WIFI_ETHERNET_HEADER_LEN ||
        ethernet_capacity < WIFI_ETHERNET_HEADER_LEN + payload_len) return false;
    memcpy(ethernet, frame + 4, 6);       /* Addr1 is the Ethernet destination. */
    memcpy(ethernet + 6, frame + 16, 6); /* Addr3 is the Ethernet source. */
    ethernet[12] = (uint8_t)(ether_type >> 8);
    ethernet[13] = (uint8_t)ether_type;
    memcpy(ethernet + WIFI_ETHERNET_HEADER_LEN, snap + WIFI_SNAP_LEN, payload_len);
    *ethernet_len = WIFI_ETHERNET_HEADER_LEN + payload_len;
    return true;
}

bool WifiEthernetTo80211(const uint8_t* ethernet, size_t ethernet_len,
                         const uint8_t station_mac[6], const uint8_t bssid[6],
                         uint8_t* frame, size_t frame_capacity, size_t* frame_len) {
    if (frame_len) *frame_len = 0;
    if (!ethernet || !station_mac || !bssid || !frame || !frame_len ||
        ethernet_len < WIFI_ETHERNET_HEADER_LEN ||
        ethernet_len > WIFI_ETHERNET_HEADER_LEN + WIFI_ETHERNET_MTU) return false;
    uint16_t ether_type = read_be16(ethernet + 12);
    if (ether_type < 0x0600) return false;
    size_t payload_len = ethernet_len - WIFI_ETHERNET_HEADER_LEN;
    size_t required = 24 + WIFI_SNAP_LEN + payload_len;
    if (required > frame_capacity) return false;
    memset(frame, 0, required);
    write_le16(frame, WIFI_FC_TYPE_DATA | WIFI_FC_TODS);
    memcpy(frame + 4, bssid, 6);             /* Addr1: receiver/BSSID. */
    memcpy(frame + 10, station_mac, 6);      /* Addr2: transmitter. */
    memcpy(frame + 16, ethernet, 6);         /* Addr3: destination. */
    /* Sequence control remains zero; the radio driver supplies sequence bits. */
    uint8_t* snap = frame + 24;
    snap[0] = 0xaa; snap[1] = 0xaa; snap[2] = 0x03;
    snap[3] = 0x00; snap[4] = 0x00; snap[5] = 0x00;
    snap[6] = ethernet[12]; snap[7] = ethernet[13];
    memcpy(snap + WIFI_SNAP_LEN, ethernet + WIFI_ETHERNET_HEADER_LEN, payload_len);
    *frame_len = required;
    return true;
}
