#include "../src/include/wifi_station.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static bool fake_start_scan(void* context) {
    unsigned* calls = (unsigned*)context;
    ++*calls;
    return true;
}

static WIFI_BSS_INFO make_bss(uint8_t id) {
    WIFI_BSS_INFO bss = {0};
    bss.bssid[0] = 0x02;
    bss.bssid[4] = 0x10;
    bss.bssid[5] = id;
    memcpy(bss.ssid, "ap-", 3);
    bss.ssid[3] = (uint8_t)('0' + id % 10);
    bss.ssid_length = 4;
    return bss;
}

int main(void) {
    unsigned start_calls = 0;
    WIFI_STATION_RADIO_OPS scan_only_ops = {.start_scan = fake_start_scan};
    WIFI_STATION scan_only_station;
    const uint8_t no_station_mac[6] = {0};
    assert(WifiStationInit(&scan_only_station, no_station_mac,
                           &scan_only_ops, &start_calls));
    assert(WifiStationStartScan(&scan_only_station));
    assert(start_calls == 1 && scan_only_station.scan_active &&
           scan_only_station.state == WIFI_STATION_SCANNING);

    WIFI_STATION station = {0};
    station.scan_active = true;
    station.state = WIFI_STATION_SCANNING;

    WIFI_BSS_INFO first = make_bss(1);
    assert(WifiStationOnBssResult(&station, &first, -65));
    assert(station.scan_count == 1 && station.scan_results[0].rssi_dbm == -65);

    WIFI_BSS_INFO duplicate = first;
    duplicate.beacon_interval = 200;
    assert(WifiStationOnBssResult(&station, &duplicate, -42));
    assert(station.scan_count == 1 && station.scan_results[0].rssi_dbm == -42);
    assert(station.scan_results[0].bss.beacon_interval == 200);

    WIFI_BSS_INFO hidden = make_bss(2);
    hidden.hidden_ssid = true;
    hidden.ssid_length = 0;
    assert(!WifiStationOnBssResult(&station, &hidden, -20));
    WIFI_BSS_INFO multicast = make_bss(3);
    multicast.bssid[0] |= 1U;
    assert(!WifiStationOnBssResult(&station, &multicast, -10));
    assert(station.scan_count == 1);

    station.scan_count = 0;
    for (uint8_t i = 0; i < WIFI_STATION_MAX_BSS; ++i) {
        WIFI_BSS_INFO bss = make_bss((uint8_t)(i + 1U));
        assert(WifiStationOnBssResult(&station, &bss, -70));
    }
    WIFI_BSS_INFO weak = make_bss(80);
    assert(!WifiStationOnBssResult(&station, &weak, -80));
    WIFI_BSS_INFO strong = make_bss(81);
    assert(WifiStationOnBssResult(&station, &strong, -25));
    assert(station.scan_count == WIFI_STATION_MAX_BSS);
    assert(memcmp(station.scan_results[0].bss.bssid, strong.bssid, 6) == 0);

    WIFI_STATION imported = {0};
    imported.scan_active = true;
    imported.state = WIFI_STATION_SCANNING;
    WIFI_STATION_SCAN_RESULT results[2] = {
        {.bss = make_bss(90), .rssi_dbm = -55},
        {.bss = make_bss(91), .rssi_dbm = -35},
    };
    assert(WifiStationImportScanResults(&imported, results, 2, true));
    assert(!imported.scan_active && imported.state == WIFI_STATION_IDLE);
    assert(imported.scan_count == 2);

    WIFI_STATION failed = {0};
    failed.scan_active = true;
    assert(WifiStationImportScanResults(&failed, NULL, 0, false));
    assert(!failed.scan_active && failed.state == WIFI_STATION_FAILED);

    puts("Wi-Fi station scan cache/import vectors passed");
    return 0;
}
