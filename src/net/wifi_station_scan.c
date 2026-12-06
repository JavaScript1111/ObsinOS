#include "../include/wifi_station.h"
#include "../include/rtl.h"

static bool station_cache_bss(WIFI_STATION* station,
                              const WIFI_BSS_INFO* bss, int8_t rssi_dbm) {
    if (!station || !bss || !station->scan_active || bss->hidden_ssid ||
        bss->ssid_length == 0 || bss->ssid_length > WIFI_SSID_MAX_LEN ||
        bss->bssid[0] & 1U)
        return false;

    for (uint8_t i = 0; i < station->scan_count; ++i) {
        WIFI_STATION_SCAN_RESULT* result = &station->scan_results[i];
        if (memcmp(result->bss.bssid, bss->bssid, sizeof(bss->bssid)) == 0) {
            result->bss = *bss;
            result->rssi_dbm = rssi_dbm;
            return true;
        }
    }

    if (station->scan_count < WIFI_STATION_MAX_BSS) {
        WIFI_STATION_SCAN_RESULT* result =
            &station->scan_results[station->scan_count++];
        result->bss = *bss;
        result->rssi_dbm = rssi_dbm;
        return true;
    }

    uint8_t weakest = 0;
    for (uint8_t i = 1; i < station->scan_count; ++i)
        if (station->scan_results[i].rssi_dbm <
            station->scan_results[weakest].rssi_dbm)
            weakest = i;
    if (rssi_dbm <= station->scan_results[weakest].rssi_dbm) return false;
    station->scan_results[weakest].bss = *bss;
    station->scan_results[weakest].rssi_dbm = rssi_dbm;
    return true;
}

bool WifiStationOnBssResult(WIFI_STATION* station, const WIFI_BSS_INFO* bss,
                            int8_t rssi_dbm) {
    return station_cache_bss(station, bss, rssi_dbm);
}

bool WifiStationOnBeacon(WIFI_STATION* station, const uint8_t* frame,
                         size_t length, int8_t rssi_dbm) {
    if (!station || !station->scan_active) return false;
    WIFI_BSS_INFO parsed;
    if (!WifiParseBssFrame(frame, length, &parsed)) return false;
    return station_cache_bss(station, &parsed, rssi_dbm);
}

bool WifiStationImportScanResults(WIFI_STATION* station,
                                  const WIFI_STATION_SCAN_RESULT* results,
                                  size_t result_count, bool success) {
    if (!station || !station->scan_active ||
        (result_count != 0 && !results))
        return false;

    if (result_count > WIFI_STATION_MAX_BSS)
        result_count = WIFI_STATION_MAX_BSS;
    for (size_t i = 0; i < result_count; ++i)
        (void)station_cache_bss(station, &results[i].bss,
                                results[i].rssi_dbm);

    WifiStationOnScanComplete(station, success);
    return true;
}

void WifiStationOnScanComplete(WIFI_STATION* station, bool success) {
    if (!station || !station->scan_active) return;
    station->scan_active = false;
    station->state = success ? WIFI_STATION_IDLE : WIFI_STATION_FAILED;
}
