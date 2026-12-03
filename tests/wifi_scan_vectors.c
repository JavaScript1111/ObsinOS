#include "../src/include/wifi_scan.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t make_wpa2_beacon(uint8_t* frame, bool probe_response) {
    memset(frame, 0, 96);
    frame[0] = probe_response ? 0x50 : 0x80;
    frame[10] = 0x02; frame[11] = 0x11; frame[12] = 0x22;
    frame[13] = 0x33; frame[14] = 0x44; frame[15] = 0x55;
    memcpy(frame + 16, frame + 10, 6);
    frame[24] = 0x78; frame[25] = 0x56; frame[32] = 100;
    frame[34] = 0x11; /* ESS + privacy */

    size_t n = 36;
    frame[n++] = 0; frame[n++] = 6;
    memcpy(frame + n, "lab-ap", 6); n += 6;
    frame[n++] = 48; frame[n++] = 18;
    frame[n++] = 1; frame[n++] = 0; /* RSN version */
    frame[n++] = 0; frame[n++] = 0x0F; frame[n++] = 0xAC; frame[n++] = 4; /* group CCMP */
    frame[n++] = 1; frame[n++] = 0; /* one pairwise suite */
    frame[n++] = 0; frame[n++] = 0x0F; frame[n++] = 0xAC; frame[n++] = 4; /* pairwise CCMP */
    frame[n++] = 1; frame[n++] = 0; /* one AKM */
    frame[n++] = 0; frame[n++] = 0x0F; frame[n++] = 0xAC; frame[n++] = 2; /* PSK */
    return n;
}

int main(void) {
    uint8_t frame[96];
    WIFI_BSS_INFO info;
    size_t length = make_wpa2_beacon(frame, false);

    assert(WifiParseBssFrame(frame, length, &info));
    assert(memcmp(info.ssid, "lab-ap", 6) == 0 && info.ssid_length == 6);
    assert(memcmp(info.bssid, frame + 16, 6) == 0);
    assert(info.beacon_interval == 100 && info.timestamp == 0x5678);
    assert(info.privacy && info.has_rsn && info.wpa2_psk_ccmp);

    length = make_wpa2_beacon(frame, true);
    assert(WifiParseBssFrame(frame, length, &info));

    /* Open AP with a hidden SSID is structurally valid, not WPA2 secured. */
    memset(frame, 0, sizeof(frame));
    frame[0] = 0x80; frame[10] = 2; frame[16] = 2;
    frame[32] = 100; frame[36] = 0; frame[37] = 0;
    assert(WifiParseBssFrame(frame, 38, &info));
    assert(info.hidden_ssid && !info.has_rsn && !info.wpa2_psk_ccmp && !info.privacy);

    /* Reject truncation, duplicate SSID, malformed RSN and multicast BSSID. */
    length = make_wpa2_beacon(frame, false);
    assert(!WifiParseBssFrame(frame, length - 1, &info));
    frame[length++] = 0; frame[length++] = 0;
    assert(!WifiParseBssFrame(frame, length, &info));
    length = make_wpa2_beacon(frame, false);
    frame[53] = 0xFF; /* impossible pairwise suite count */
    assert(!WifiParseBssFrame(frame, length, &info));
    length = make_wpa2_beacon(frame, false);
    frame[16] |= 1;
    assert(!WifiParseBssFrame(frame, length, &info));
    length = make_wpa2_beacon(frame, false);
    frame[0] = 0x08; /* data frame, not a beacon/probe response */
    assert(!WifiParseBssFrame(frame, length, &info));

    assert(WifiChannelToFrequencyMhz(2, 1) == 2412);
    assert(WifiChannelToFrequencyMhz(2, 14) == 2484);
    assert(WifiChannelToFrequencyMhz(2, 15) == 0);
    assert(WifiChannelToFrequencyMhz(5, 36) == 5180);
    assert(WifiChannelToFrequencyMhz(5, 149) == 5745);
    assert(WifiChannelToFrequencyMhz(5, 184) == 4920);
    assert(WifiChannelToFrequencyMhz(6, 5) == 0);

    puts("Linux-referenced Wi-Fi BSS/RSN parser vectors passed");
    return 0;
}
