#ifndef OBSINOS_WIFI_SCAN_H
#define OBSINOS_WIFI_SCAN_H

#include "types.h"
#include "wpa2.h"

#define WIFI_SSID_MAX_LEN 32U

typedef struct {
    uint8_t bssid[6];
    uint8_t ssid[WIFI_SSID_MAX_LEN];
    uint8_t ssid_length;
    uint16_t capability;
    uint16_t beacon_interval;
    uint64_t timestamp;
    bool hidden_ssid;
    bool privacy;
    bool has_rsn;
    bool wpa2_psk_ccmp;
    uint8_t rsn_ie[WPA2_RSN_IE_MAX_LEN];
    uint16_t rsn_ie_length;
} WIFI_BSS_INFO;

/* Parse bounded 802.11 Beacon/Probe Response frames and their SSID/RSN IEs.
 * Returns false for truncation, malformed/duplicate SSID or RSN IEs, and
 * non-beacon/probe-response frames. This is a parser, not a radio scanner. */
bool WifiParseBssFrame(const uint8_t* frame, size_t length, WIFI_BSS_INFO* result);

/* IEEE 802.11 channel-to-frequency mapping for 2.4/5 GHz scan channels.
 * Returns 0 for channels outside the supported mapping. */
uint16_t WifiChannelToFrequencyMhz(uint8_t band_ghz, uint16_t channel);

#endif
