#include "../include/wifi_mgmt.h"
#include <string.h>

#define IEEE80211_HEADER_LEN 24U
#define IEEE80211_FTYPE_MASK 0x000CU
#define IEEE80211_STYPE_MASK 0x00F0U
#define IEEE80211_FTYPE_MGMT 0x0000U
#define IEEE80211_STYPE_ASSOC_REQ 0x0000U
#define IEEE80211_STYPE_ASSOC_RESP 0x0010U
#define IEEE80211_STYPE_AUTH 0x00B0U
#define IEEE80211_CAPABILITY_ESS (1U << 0)
#define IEEE80211_CAPABILITY_PRIVACY (1U << 4)
#define IEEE80211_LISTEN_INTERVAL 10U
#define IEEE80211_EID_SSID 0U
#define IEEE80211_EID_SUPPORTED_RATES 1U
#define IEEE80211_EID_RSN 48U
#define IEEE80211_EID_EXT_SUPPORTED_RATES 50U
#define WIFI_MGMT_SEQUENCE_MASK 0x0FFFU

static const uint8_t supported_rates[] = {
    0x82U, 0x84U, 0x8BU, 0x96U, 0x0CU, 0x12U, 0x18U, 0x24U
};
static const uint8_t extended_rates[] = {0x30U, 0x48U, 0x60U, 0x6CU};

static void write_le16(uint8_t* bytes, uint16_t value) {
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
}

static uint16_t read_le16(const uint8_t* bytes) {
    return (uint16_t)bytes[0] | (uint16_t)((uint16_t)bytes[1] << 8);
}

static bool valid_mac(const uint8_t mac[6]) {
    if (!mac || (mac[0] & 1U)) return false;
    uint8_t any = 0;
    for (uint8_t i = 0; i < 6U; ++i) any |= mac[i];
    return any != 0;
}

static bool frame_header(uint8_t* frame, const uint8_t station_mac[6],
                         const uint8_t bssid[6], uint16_t subtype,
                         uint16_t sequence_number) {
    if (!frame || !valid_mac(station_mac) || !valid_mac(bssid) ||
        sequence_number > WIFI_MGMT_SEQUENCE_MASK) return false;
    memset(frame, 0, IEEE80211_HEADER_LEN);
    write_le16(frame, subtype);
    memcpy(frame + 4U, bssid, 6U);   /* receiver */
    memcpy(frame + 10U, station_mac, 6U); /* transmitter */
    memcpy(frame + 16U, bssid, 6U);  /* BSSID */
    write_le16(frame + 22U, (uint16_t)(sequence_number << 4));
    return true;
}

static bool response_header(const uint8_t* frame, size_t frame_length,
                           const uint8_t station_mac[6],
                           const uint8_t bssid[6], uint16_t subtype,
                           size_t minimum_length) {
    if (!frame || frame_length < minimum_length || !valid_mac(station_mac) ||
        !valid_mac(bssid)) return false;
    uint16_t fc = read_le16(frame);
    if ((fc & IEEE80211_FTYPE_MASK) != IEEE80211_FTYPE_MGMT ||
        (fc & IEEE80211_STYPE_MASK) != subtype || (fc & 0x0003U) != 0)
        return false;
    return memcmp(frame + 4U, station_mac, 6U) == 0 &&
           memcmp(frame + 10U, bssid, 6U) == 0 &&
           memcmp(frame + 16U, bssid, 6U) == 0;
}

bool WifiBuildOpenSystemAuthRequest(const uint8_t station_mac[6],
                                    const uint8_t bssid[6],
                                    uint16_t sequence_number,
                                    uint8_t* frame, size_t capacity,
                                    size_t* frame_length) {
    if (frame_length) *frame_length = 0;
    const size_t required = IEEE80211_HEADER_LEN + 6U;
    if (!frame || !frame_length || capacity < required ||
        !frame_header(frame, station_mac, bssid, IEEE80211_STYPE_AUTH,
                      sequence_number)) return false;
    write_le16(frame + IEEE80211_HEADER_LEN, 0U); /* Open System */
    write_le16(frame + IEEE80211_HEADER_LEN + 2U, 1U); /* transaction 1 */
    write_le16(frame + IEEE80211_HEADER_LEN + 4U, 0U);
    *frame_length = required;
    return true;
}

bool WifiBuildWpa2AssociationRequest(const uint8_t station_mac[6],
                                     const WIFI_BSS_INFO* bss,
                                     uint16_t sequence_number,
                                     uint8_t* frame, size_t capacity,
                                     size_t* frame_length) {
    if (frame_length) *frame_length = 0;
    if (!frame || !frame_length || !bss || !valid_mac(station_mac) ||
        !valid_mac(bss->bssid) || bss->ssid_length == 0 ||
        bss->ssid_length > WIFI_SSID_MAX_LEN || !bss->has_rsn ||
        !bss->wpa2_psk_ccmp || bss->rsn_ie_length < 2U ||
        bss->rsn_ie_length > sizeof(bss->rsn_ie) ||
        bss->rsn_ie[0] != IEEE80211_EID_RSN ||
        (size_t)bss->rsn_ie[1] + 2U != bss->rsn_ie_length)
        return false;

    size_t required = IEEE80211_HEADER_LEN + 4U + 2U + bss->ssid_length +
                      2U + sizeof(supported_rates) +
                      2U + sizeof(extended_rates) + bss->rsn_ie_length;
    if (capacity < required ||
        !frame_header(frame, station_mac, bss->bssid,
                      IEEE80211_STYPE_ASSOC_REQ, sequence_number))
        return false;

    size_t offset = IEEE80211_HEADER_LEN;
    uint16_t capability = IEEE80211_CAPABILITY_ESS |
        (bss->privacy ? IEEE80211_CAPABILITY_PRIVACY : 0U);
    write_le16(frame + offset, capability);
    write_le16(frame + offset + 2U, IEEE80211_LISTEN_INTERVAL);
    offset += 4U;

    frame[offset++] = IEEE80211_EID_SSID;
    frame[offset++] = bss->ssid_length;
    memcpy(frame + offset, bss->ssid, bss->ssid_length);
    offset += bss->ssid_length;

    frame[offset++] = IEEE80211_EID_SUPPORTED_RATES;
    frame[offset++] = sizeof(supported_rates);
    memcpy(frame + offset, supported_rates, sizeof(supported_rates));
    offset += sizeof(supported_rates);

    frame[offset++] = IEEE80211_EID_EXT_SUPPORTED_RATES;
    frame[offset++] = sizeof(extended_rates);
    memcpy(frame + offset, extended_rates, sizeof(extended_rates));
    offset += sizeof(extended_rates);

    memcpy(frame + offset, bss->rsn_ie, bss->rsn_ie_length);
    offset += bss->rsn_ie_length;
    *frame_length = offset;
    return true;
}

bool WifiParseOpenSystemAuthResponse(const uint8_t* frame, size_t frame_length,
                                     const uint8_t station_mac[6],
                                     const uint8_t bssid[6]) {
    if (!response_header(frame, frame_length, station_mac, bssid,
                         IEEE80211_STYPE_AUTH, IEEE80211_HEADER_LEN + 6U))
        return false;
    return read_le16(frame + 24U) == 0U &&
           read_le16(frame + 26U) == 2U &&
           read_le16(frame + 28U) == 0U;
}

bool WifiParseAssociationResponse(const uint8_t* frame, size_t frame_length,
                                  const uint8_t station_mac[6],
                                  const uint8_t bssid[6],
                                  uint16_t* status_code, uint16_t* aid) {
    if (!status_code || !aid ||
        !response_header(frame, frame_length, station_mac, bssid,
                         IEEE80211_STYPE_ASSOC_RESP,
                         IEEE80211_HEADER_LEN + 6U)) return false;
    *status_code = read_le16(frame + 26U);
    *aid = (uint16_t)(read_le16(frame + 28U) & 0x3FFFU);
    if (*status_code == 0U && (*aid == 0U || *aid > 2007U)) return false;
    return true;
}
