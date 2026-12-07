#include "../src/net/iwl_umac_scan.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    uint8_t payload[IWL_HCMD_MAX_PAYLOAD];
    size_t length = 999;
    if (!IwlUmacScanBuildConfigV5(payload, sizeof(payload), 3, 3, &length) ||
        length != 12 || payload[0] != 0 || payload[1] != 0 ||
        payload[2] != 0 || payload[3] != 0 ||
        payload[4] != 3 || payload[5] != 0 || payload[8] != 3) {
        fprintf(stderr, "AX200 UMAC scan config v5 bytes mismatch\n");
        return 1;
    }
    if (IwlUmacScanBuildConfigV5(payload, sizeof(payload), 0, 3, &length) ||
        length != 0) {
        fprintf(stderr, "AX200 scan config accepted an empty TX chain mask\n");
        return 1;
    }

    memset(payload, 0xAA, sizeof(payload));
    if (!IwlUmacScanBuildPassiveRequestV12(payload, sizeof(payload), 0,
                                            &length) ||
        length != IWL_UMAC_SCAN_V12_PAYLOAD_BYTES || length > sizeof(payload)) {
        fprintf(stderr, "AX200 passive UMAC scan v12 request did not fit\n");
        return 1;
    }
    if (payload[0] != 0 || payload[1] != 0 || payload[2] != 0 || payload[3] != 0 ||
        payload[4] != 0 || payload[8] != 0x02 || payload[9] != 0x08 ||
        payload[44] != 0 || payload[45] != 13 || payload[52] != 1 ||
        payload[53] != 0 || payload[54] != 1 || payload[55] != 0 ||
        payload[48 + 12U * 8U + 4U] != 13 ||
        payload[length - 1U] != 0) {
        fprintf(stderr, "AX200 passive UMAC scan v12 channel/flags layout mismatch\n");
        return 1;
    }
    if (IwlUmacScanBuildPassiveRequestV12(payload, length - 1U, 0, &length) ||
        length != 0) {
        fprintf(stderr, "AX200 passive scan builder accepted a truncated destination\n");
        return 1;
    }

    /* RX_MPDU v1: 4-byte result prefix, 48-byte descriptor, then frame. */
    uint8_t rx_payload[52U + 38U] = {0};
    rx_payload[4] = 38;
    rx_payload[20] = 1; /* RX_MPDU_STATUS_CRC_OK */
    rx_payload[36] = 42;
    rx_payload[37] = 67;
    uint8_t* beacon = rx_payload + 52;
    beacon[0] = 0x80;
    beacon[10] = 0x02;
    beacon[11] = 0x11;
    beacon[12] = 0x22;
    beacon[13] = 0x33;
    beacon[14] = 0x44;
    beacon[15] = 0x55;
    memcpy(beacon + 16, beacon + 10, 6);
    beacon[32] = 100;
    beacon[36] = 0; /* valid hidden SSID IE */
    beacon[37] = 0;
    WIFI_BSS_INFO bss;
    int8_t rssi = 0;
    if (!IwlUmacScanParseRxMpduV1(rx_payload, sizeof(rx_payload), &bss,
                                  &rssi) ||
        !bss.hidden_ssid || rssi != -42 || bss.beacon_interval != 100) {
        fprintf(stderr, "AX200 RX_MPDU v1 Beacon decode failed\n");
        return 1;
    }
    uint8_t decoded[64];
    size_t decoded_length = 0;
    int8_t decoded_rssi = 0;
    if (!IwlUmacScanExtractRxMpduV1(rx_payload, sizeof(rx_payload), decoded,
                                    sizeof(decoded), &decoded_length,
                                    &decoded_rssi) ||
        decoded_length != 38 || decoded_rssi != -42 ||
        memcmp(decoded, beacon, decoded_length) != 0 ||
        IwlUmacScanExtractRxMpduV1(rx_payload, sizeof(rx_payload), decoded,
                                   decoded_length - 1U, &decoded_length,
                                   &decoded_rssi)) {
        fprintf(stderr, "AX200 RX_MPDU raw frame extraction failed\n");
        return 1;
    }
    rx_payload[20] = 0;
    if (IwlUmacScanParseRxMpduV1(rx_payload, sizeof(rx_payload), &bss,
                                 &rssi)) {
        fprintf(stderr, "AX200 RX_MPDU accepted a frame with bad CRC\n");
        return 1;
    }
    rx_payload[20] = 1;
    if (IwlUmacScanParseRxMpduV1(rx_payload, sizeof(rx_payload) - 1U, &bss,
                                 &rssi)) {
        fprintf(stderr, "AX200 RX_MPDU accepted a truncated frame\n");
        return 1;
    }

    puts("AX200 passive UMAC scan command and RX vectors passed");
    return 0;
}
