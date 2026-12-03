#include "wifi_netif.h"
#include <stdio.h>
#include <string.h>

static int expect_equal(const uint8_t* left, const uint8_t* right, size_t len) {
    return memcmp(left, right, len) == 0;
}

int main(void) {
    const uint8_t station[6] = {0x02, 0x10, 0x20, 0x30, 0x40, 0x50};
    const uint8_t bssid[6] = {0x02, 0xaa, 0xbb, 0xcc, 0xdd, 0xee};
    const uint8_t destination[6] = {0x02, 0x01, 0x02, 0x03, 0x04, 0x05};
    const uint8_t source[6] = {0x02, 0x06, 0x07, 0x08, 0x09, 0x0a};
    const uint8_t payload[] = {0x45, 0x00, 0x00, 0x05, 0x7f};
    uint8_t ethernet[64] = {0};
    memcpy(ethernet, destination, 6);
    memcpy(ethernet + 6, source, 6);
    ethernet[12] = 0x08;
    ethernet[13] = 0x00;
    memcpy(ethernet + 14, payload, sizeof(payload));

    uint8_t wireless[128];
    size_t wireless_len = 0;
    if (!WifiEthernetTo80211(ethernet, 14 + sizeof(payload), station, bssid,
                             wireless, sizeof(wireless), &wireless_len) ||
        wireless_len != 24 + 8 + sizeof(payload) ||
        wireless[0] != 0x08 || wireless[1] != 0x01 ||
        !expect_equal(wireless + 4, bssid, 6) ||
        !expect_equal(wireless + 10, station, 6) ||
        !expect_equal(wireless + 16, destination, 6) ||
        memcmp(wireless + 24, "\xaa\xaa\x03\x00\x00\x00\x08\x00", 8) != 0 ||
        memcmp(wireless + 32, payload, sizeof(payload)) != 0) {
        fprintf(stderr, "Ethernet-to-802.11 encapsulation failed\n");
        return 1;
    }

    /* AP-to-station From-DS frame; addr1=DA, addr2=BSSID, addr3=SA. */
    uint8_t from_ds[64] = {0};
    from_ds[0] = 0x08;
    from_ds[1] = 0x02;
    memcpy(from_ds + 4, destination, 6);
    memcpy(from_ds + 10, bssid, 6);
    memcpy(from_ds + 16, source, 6);
    memcpy(from_ds + 24, "\xaa\xaa\x03\x00\x00\x00\x08\x00", 8);
    memcpy(from_ds + 32, payload, sizeof(payload));
    uint8_t decoded[64];
    size_t decoded_len = 0;
    if (!Wifi80211ToEthernet(from_ds, 32 + sizeof(payload), decoded,
                             sizeof(decoded), &decoded_len) ||
        decoded_len != 14 + sizeof(payload) ||
        memcmp(decoded, ethernet, decoded_len) != 0) {
        fprintf(stderr, "802.11-to-Ethernet decapsulation failed\n");
        return 1;
    }

    /* QoS From-DS headers are parsed with their 2-byte QoS control field. */
    uint8_t qos_from_ds[66] = {0};
    qos_from_ds[0] = 0x88;
    qos_from_ds[1] = 0x02;
    memcpy(qos_from_ds + 4, destination, 6);
    memcpy(qos_from_ds + 10, bssid, 6);
    memcpy(qos_from_ds + 16, source, 6);
    qos_from_ds[24] = 5;
    memcpy(qos_from_ds + 26, from_ds + 24, 8 + sizeof(payload));
    if (!Wifi80211ToEthernet(qos_from_ds, 34 + sizeof(payload), decoded,
                             sizeof(decoded), &decoded_len) ||
        decoded_len != 14 + sizeof(payload) ||
        memcmp(decoded, ethernet, decoded_len) != 0) {
        fprintf(stderr, "QoS 802.11-to-Ethernet decapsulation failed\n");
        return 1;
    }

    from_ds[1] |= 0x40; /* Protected must not bypass the CCMP verification step. */
    if (Wifi80211ToEthernet(from_ds, 32 + sizeof(payload), decoded,
                            sizeof(decoded), &decoded_len)) {
        fprintf(stderr, "Protected 802.11 frame bypassed CCMP gate\n");
        return 1;
    }
    from_ds[1] = 0x01; /* To-DS is outbound; reject on the receive side. */
    if (Wifi80211ToEthernet(from_ds, 32 + sizeof(payload), decoded,
                            sizeof(decoded), &decoded_len)) {
        fprintf(stderr, "To-DS frame accepted as inbound\n");
        return 1;
    }

    puts("802.11/Ethernet station bridge vectors passed");
    return 0;
}
