#include "../include/wifi_scan.h"
#include "../include/rtl.h"

#define IEEE80211_MGMT_HEADER_LEN 24U
#define IEEE80211_BEACON_FIXED_LEN 12U
#define IEEE80211_BSS_FIXED_LEN (IEEE80211_MGMT_HEADER_LEN + IEEE80211_BEACON_FIXED_LEN)
#define IEEE80211_FTYPE_MGMT 0U
#define IEEE80211_STYPE_PROBE_RESP 5U
#define IEEE80211_STYPE_BEACON 8U
#define IEEE80211_EID_SSID 0U
#define IEEE80211_EID_RSN 48U
#define IEEE80211_CAPABILITY_PRIVACY (1U << 4)

static uint16_t read_le16(const uint8_t* p) {
    return (uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8);
}

static uint64_t read_le64(const uint8_t* p) {
    uint64_t value = 0;
    for (unsigned i = 0; i < 8; i++) value |= (uint64_t)p[i] << (8U * i);
    return value;
}

static bool suite_is_ccmp(const uint8_t* suite) {
    return suite[0] == 0x00 && suite[1] == 0x0F &&
           suite[2] == 0xAC && suite[3] == 0x04;
}

static bool suite_is_psk(const uint8_t* suite) {
    return suite[0] == 0x00 && suite[1] == 0x0F &&
           suite[2] == 0xAC && suite[3] == 0x02;
}

static bool parse_rsn(const uint8_t* data, size_t length, bool* psk_ccmp) {
    if (!data || !psk_ccmp || length < 18U) return false;
    *psk_ccmp = false;
    size_t offset = 0;

    /* WPA2 RSN version 1, followed by group cipher and counted suite arrays. */
    if (read_le16(data + offset) != 1U) return false;
    offset += 2;
    bool group_ccmp = suite_is_ccmp(data + offset);
    offset += 4;

    if (length - offset < 2) return false;
    uint16_t pairwise_count = read_le16(data + offset);
    offset += 2;
    if (pairwise_count == 0 || pairwise_count > (length - offset) / 4U) return false;
    bool pairwise_ccmp = false;
    for (uint16_t i = 0; i < pairwise_count; i++, offset += 4)
        pairwise_ccmp |= suite_is_ccmp(data + offset);

    if (length - offset < 2) return false;
    uint16_t akm_count = read_le16(data + offset);
    offset += 2;
    if (akm_count == 0 || akm_count > (length - offset) / 4U) return false;
    bool akm_psk = false;
    for (uint16_t i = 0; i < akm_count; i++, offset += 4)
        akm_psk |= suite_is_psk(data + offset);

    /* Optional RSN capabilities, PMKID list, and group-management suite.
       Validate any present optional fields too; ignore unknown trailing data. */
    if (offset < length) {
        if (length - offset < 2) return false;
        offset += 2;
    }
    if (offset < length) {
        if (length - offset < 2) return false;
        uint16_t pmkid_count = read_le16(data + offset);
        offset += 2;
        if (pmkid_count > (length - offset) / 16U) return false;
        offset += (size_t)pmkid_count * 16U;
    }
    if (offset < length && length - offset != 4U) return false;

    *psk_ccmp = group_ccmp && pairwise_ccmp && akm_psk;
    return true;
}

bool WifiParseBssFrame(const uint8_t* frame, size_t length, WIFI_BSS_INFO* result) {
    if (!frame || !result || length < IEEE80211_BSS_FIXED_LEN) return false;
    uint16_t frame_control = read_le16(frame);
    uint8_t frame_type = (uint8_t)((frame_control >> 2) & 0x3U);
    uint8_t frame_subtype = (uint8_t)((frame_control >> 4) & 0xFU);
    if (frame_type != IEEE80211_FTYPE_MGMT ||
        (frame_subtype != IEEE80211_STYPE_BEACON &&
         frame_subtype != IEEE80211_STYPE_PROBE_RESP) ||
        (frame_control & 0x0003U) != 0) return false;

    WIFI_BSS_INFO parsed = {0};
    const uint8_t* bssid = frame + 16;
    bool all_zero = true;
    for (unsigned i = 0; i < 6; i++) all_zero &= bssid[i] == 0;
    if (all_zero || (bssid[0] & 1U)) return false;
    memcpy(parsed.bssid, bssid, sizeof(parsed.bssid));
    parsed.timestamp = read_le64(frame + IEEE80211_MGMT_HEADER_LEN);
    parsed.beacon_interval = read_le16(frame + 32);
    parsed.capability = read_le16(frame + 34);
    parsed.privacy = (parsed.capability & IEEE80211_CAPABILITY_PRIVACY) != 0;

    size_t offset = IEEE80211_BSS_FIXED_LEN;
    bool seen_ssid = false;
    bool seen_rsn = false;
    while (offset < length) {
        if (length - offset < 2) return false;
        uint8_t id = frame[offset];
        size_t element_length = frame[offset + 1];
        offset += 2;
        if (element_length > length - offset) return false;

        if (id == IEEE80211_EID_SSID) {
            if (seen_ssid || element_length > WIFI_SSID_MAX_LEN) return false;
            seen_ssid = true;
            parsed.ssid_length = (uint8_t)element_length;
            parsed.hidden_ssid = element_length == 0;
            if (element_length) memcpy(parsed.ssid, frame + offset, element_length);
        } else if (id == IEEE80211_EID_RSN) {
            if (seen_rsn) return false;
            seen_rsn = true;
            if (!parse_rsn(frame + offset, element_length, &parsed.wpa2_psk_ccmp))
                return false;
            parsed.has_rsn = true;
            parsed.rsn_ie[0] = id;
            parsed.rsn_ie[1] = (uint8_t)element_length;
            memcpy(parsed.rsn_ie + 2U, frame + offset, element_length);
            parsed.rsn_ie_length = (uint16_t)(element_length + 2U);
        }
        offset += element_length;
    }
    if (!seen_ssid) return false;
    *result = parsed;
    return true;
}

uint16_t WifiChannelToFrequencyMhz(uint8_t band_ghz, uint16_t channel) {
    /* Channel assignments follow the mapping used by Linux cfg80211's
       ieee80211_channel_to_freq_khz(), limited to the 2.4/5 GHz bands. */
    if (band_ghz == 2) {
        if (channel >= 1 && channel <= 13) return (uint16_t)(2407U + 5U * channel);
        if (channel == 14) return 2484;
        return 0;
    }
    if (band_ghz == 5) {
        if (channel >= 182 && channel <= 196)
            return (uint16_t)(4000U + 5U * channel);
        if (channel >= 1 && channel <= 177)
            return (uint16_t)(5000U + 5U * channel);
    }
    return 0;
}
