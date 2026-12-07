#include "../src/include/wifi_mgmt.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static WIFI_BSS_INFO make_wpa2_bss(void) {
    WIFI_BSS_INFO bss = {0};
    const uint8_t rsn[] = {
        48, 18, 1, 0, 0, 0x0F, 0xAC, 4, 1, 0,
        0, 0x0F, 0xAC, 4, 1, 0, 0, 0x0F, 0xAC, 2
    };
    const uint8_t bssid[] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55};
    memcpy(bss.bssid, bssid, sizeof(bssid));
    memcpy(bss.ssid, "lab-ap", 6);
    bss.ssid_length = 6;
    bss.privacy = true;
    bss.has_rsn = true;
    bss.wpa2_psk_ccmp = true;
    memcpy(bss.rsn_ie, rsn, sizeof(rsn));
    bss.rsn_ie_length = sizeof(rsn);
    return bss;
}

static void set_response_addresses(uint8_t* frame, const uint8_t station[6],
                                  const uint8_t bssid[6]) {
    memcpy(frame + 4, station, 6);
    memcpy(frame + 10, bssid, 6);
    memcpy(frame + 16, bssid, 6);
}

int main(void) {
    const uint8_t station[] = {0x02, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE};
    WIFI_BSS_INFO bss = make_wpa2_bss();
    uint8_t frame[WIFI_MGMT_FRAME_MAX];
    size_t length = 0;

    assert(WifiBuildOpenSystemAuthRequest(station, bss.bssid, 0x0ABC,
                                           frame, sizeof(frame), &length));
    assert(length == 30 && frame[0] == 0xB0 && frame[1] == 0);
    assert(memcmp(frame + 4, bss.bssid, 6) == 0);
    assert(memcmp(frame + 10, station, 6) == 0);
    assert(memcmp(frame + 16, bss.bssid, 6) == 0);
    assert(frame[22] == 0xC0 && frame[23] == 0xAB);
    assert(frame[24] == 0 && frame[25] == 0);
    assert(frame[26] == 1 && frame[27] == 0);
    assert(frame[28] == 0 && frame[29] == 0);
    assert(!WifiBuildOpenSystemAuthRequest(station, bss.bssid, 1,
                                           frame, 29, &length));
    assert(length == 0);

    assert(WifiBuildWpa2AssociationRequest(station, &bss, 7, frame,
                                            sizeof(frame), &length));
    assert(length == 72 && frame[0] == 0 && frame[1] == 0);
    assert(memcmp(frame + 4, bss.bssid, 6) == 0);
    assert(memcmp(frame + 10, station, 6) == 0);
    assert(frame[22] == 0x70 && frame[23] == 0);
    assert(frame[24] == 0x11 && frame[25] == 0); /* ESS + privacy */
    assert(frame[26] == 10 && frame[27] == 0);
    assert(frame[28] == 0 && frame[29] == 6);
    assert(memcmp(frame + 30, "lab-ap", 6) == 0);
    assert(frame[36] == 1 && frame[37] == 8);
    assert(frame[46] == 50 && frame[47] == 4);
    assert(frame[52] == 48 && frame[53] == 18);
    assert(memcmp(frame + 52, bss.rsn_ie, bss.rsn_ie_length) == 0);

    uint8_t auth_response[30] = {0};
    auth_response[0] = 0xB0;
    set_response_addresses(auth_response, station, bss.bssid);
    auth_response[26] = 2;
    assert(WifiParseOpenSystemAuthResponse(auth_response,
                                            sizeof(auth_response),
                                            station, bss.bssid));
    auth_response[28] = 1;
    assert(!WifiParseOpenSystemAuthResponse(auth_response,
                                             sizeof(auth_response),
                                             station, bss.bssid));
    auth_response[28] = 0;
    auth_response[4] ^= 2;
    assert(!WifiParseOpenSystemAuthResponse(auth_response,
                                             sizeof(auth_response),
                                             station, bss.bssid));

    uint8_t assoc_response[30] = {0};
    assoc_response[0] = 0x10;
    set_response_addresses(assoc_response, station, bss.bssid);
    assoc_response[28] = 0x23;
    assoc_response[29] = 0xC0; /* AID 0x23 */
    uint16_t status = 0xFFFF;
    uint16_t aid = 0;
    assert(WifiParseAssociationResponse(assoc_response,
                                        sizeof(assoc_response), station,
                                        bss.bssid, &status, &aid));
    assert(status == 0 && aid == 0x23);
    assoc_response[26] = 1; /* AP rejection is valid, but not success. */
    assert(WifiParseAssociationResponse(assoc_response,
                                        sizeof(assoc_response), station,
                                        bss.bssid, &status, &aid));
    assert(status == 1);
    assert(!WifiParseAssociationResponse(assoc_response, 29, station,
                                          bss.bssid, &status, &aid));

    bss.has_rsn = false;
    assert(!WifiBuildWpa2AssociationRequest(station, &bss, 0, frame,
                                             sizeof(frame), &length));
    assert(length == 0);
    puts("Wi-Fi Open System auth/association management vectors passed");
    return 0;
}
