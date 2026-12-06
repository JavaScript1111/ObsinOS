#include "../include/wifi_station.h"
#include "../include/rtl.h"
#include "lwip/dhcp.h"
#include "lwip/netif.h"

static void wipe_credentials(WIFI_STATION* station) {
    if (!station) return;
    memset(station->passphrase, 0, sizeof(station->passphrase));
    station->passphrase_length = 0;
}

static void station_fail(WIFI_STATION* station) {
    if (!station) return;
    if (station->netif_added) {
        dhcp_stop(&station->netif);
        WifiLwipClearKeys(&station->lwip);
        netif_remove(&station->netif);
        station->netif_added = false;
    }
    Wpa2SupplicantClear(&station->supplicant);
    wipe_credentials(station);
    station->scan_active = false;
    station->state = WIFI_STATION_FAILED;
}

bool WifiStationInit(WIFI_STATION* station, const uint8_t station_mac[6],
                     const WIFI_STATION_RADIO_OPS* radio, void* radio_context) {
    if (!station || !station_mac || !radio || !radio->start_scan)
        return false;
    memset(station, 0, sizeof(*station));
    station->radio = *radio;
    station->radio_context = radio_context;
    memcpy(station->station_mac, station_mac, sizeof(station->station_mac));
    station->state = WIFI_STATION_IDLE;
    return true;
}

bool WifiStationStartScan(WIFI_STATION* station) {
    if (!station || station->scan_active ||
        station->state == WIFI_STATION_AUTHENTICATING ||
        station->state == WIFI_STATION_ASSOCIATING ||
        station->state == WIFI_STATION_HANDSHAKE ||
        station->state == WIFI_STATION_DHCP ||
        station->state == WIFI_STATION_ONLINE) return false;
    station->scan_count = 0;
    station->scan_active = true;
    station->state = WIFI_STATION_SCANNING;
    if (!station->radio.start_scan(station->radio_context)) {
        station->scan_active = false;
        station->state = WIFI_STATION_FAILED;
        return false;
    }
    return true;
}

bool WifiStationConnect(WIFI_STATION* station, const uint8_t* ssid,
                        size_t ssid_length, const uint8_t* passphrase,
                        size_t passphrase_length) {
    if (!station || !ssid || !passphrase ||
        (!station->radio.associate && !station->radio.send_management_frame) ||
        !station->radio.send_eapol || !station->radio.send_protected_data ||
        !station->radio.disconnect || ssid_length == 0 ||
        ssid_length > WIFI_SSID_MAX_LEN || passphrase_length < 8 ||
        passphrase_length > WIFI_STATION_PASSPHRASE_MAX || station->scan_active ||
        station->state == WIFI_STATION_AUTHENTICATING ||
        station->state == WIFI_STATION_ASSOCIATING ||
        station->state == WIFI_STATION_HANDSHAKE ||
        station->state == WIFI_STATION_DHCP ||
        station->state == WIFI_STATION_ONLINE) return false;

    int selected = -1;
    for (uint8_t i = 0; i < station->scan_count; ++i) {
        const WIFI_BSS_INFO* bss = &station->scan_results[i].bss;
        if (bss->ssid_length != ssid_length ||
            memcmp(bss->ssid, ssid, ssid_length) != 0 ||
            !bss->has_rsn || !bss->wpa2_psk_ccmp ||
            bss->rsn_ie_length < 2 ||
            (size_t)bss->rsn_ie[1] + 2U != bss->rsn_ie_length) continue;
        if (selected < 0 || station->scan_results[i].rssi_dbm >
                            station->scan_results[selected].rssi_dbm)
            selected = i;
    }
    if (selected < 0) return false;

    station->selected_bss = station->scan_results[selected].bss;
    memcpy(station->ssid, ssid, ssid_length);
    station->ssid_length = (uint8_t)ssid_length;
    memcpy(station->passphrase, passphrase, passphrase_length);
    station->passphrase_length = (uint8_t)passphrase_length;

    if (station->radio.send_management_frame) {
        uint8_t frame[WIFI_MGMT_FRAME_MAX];
        size_t frame_length = 0;
        uint16_t sequence = station->management_sequence;
        station->management_sequence = (uint16_t)((sequence + 1U) & 0x0FFFU);
        if (!WifiBuildOpenSystemAuthRequest(
                station->station_mac, station->selected_bss.bssid, sequence,
                frame, sizeof(frame), &frame_length) ||
            !station->radio.send_management_frame(station->radio_context,
                                                  frame, frame_length)) {
            memset(frame, 0, sizeof(frame));
            wipe_credentials(station);
            station->state = WIFI_STATION_FAILED;
            return false;
        }
        memset(frame, 0, sizeof(frame));
        station->state = WIFI_STATION_AUTHENTICATING;
        return true;
    }

    station->state = WIFI_STATION_ASSOCIATING;
    if (!station->radio.associate(station->radio_context,
                                  &station->selected_bss)) {
        wipe_credentials(station);
        station->state = WIFI_STATION_FAILED;
        return false;
    }
    return true;
}

bool WifiStationOnManagementFrame(WIFI_STATION* station,
                                  const uint8_t* frame, size_t frame_length) {
    if (!station || !frame || !station->radio.send_management_frame)
        return false;

    if (station->state == WIFI_STATION_AUTHENTICATING) {
        if (!WifiParseOpenSystemAuthResponse(
                frame, frame_length, station->station_mac,
                station->selected_bss.bssid)) return false;

        uint8_t request[WIFI_MGMT_FRAME_MAX];
        size_t request_length = 0;
        uint16_t sequence = station->management_sequence;
        station->management_sequence = (uint16_t)((sequence + 1U) & 0x0FFFU);
        if (!WifiBuildWpa2AssociationRequest(
                station->station_mac, &station->selected_bss, sequence,
                request, sizeof(request), &request_length) ||
            !station->radio.send_management_frame(station->radio_context,
                                                  request, request_length)) {
            memset(request, 0, sizeof(request));
            station_fail(station);
            if (station->radio.disconnect)
                station->radio.disconnect(station->radio_context);
            return false;
        }
        memset(request, 0, sizeof(request));
        station->state = WIFI_STATION_ASSOCIATING;
        return true;
    }

    if (station->state == WIFI_STATION_ASSOCIATING) {
        uint16_t status_code = 0;
        uint16_t aid = 0;
        if (!WifiParseAssociationResponse(
                frame, frame_length, station->station_mac,
                station->selected_bss.bssid, &status_code, &aid))
            return false;
        station->association_id = status_code == 0U ? aid : 0U;
        WifiStationOnAssociationComplete(station, status_code == 0U);
        return true;
    }
    return false;
}

void WifiStationOnAssociationComplete(WIFI_STATION* station, bool success) {
    if (!station || station->state != WIFI_STATION_ASSOCIATING) return;
    if (!success || station->passphrase_length < 8 ||
        !Wpa2SupplicantInitRandom(&station->supplicant,
            station->passphrase, station->passphrase_length,
            station->ssid, station->ssid_length, station->station_mac,
            station->selected_bss.bssid, station->selected_bss.rsn_ie,
            station->selected_bss.rsn_ie_length)) {
        station_fail(station);
        if (station->radio.disconnect)
                station->radio.disconnect(station->radio_context);
        return;
    }

    if (!WifiLwipAdd(&station->lwip, &station->netif, station->station_mac,
                     station->selected_bss.bssid,
                     station->radio.send_protected_data,
                     station->radio_context)) {
        station_fail(station);
        if (station->radio.disconnect)
                station->radio.disconnect(station->radio_context);
        return;
    }
    station->netif_added = true;
    netif_set_default(&station->netif);
    station->state = WIFI_STATION_HANDSHAKE;
}

bool WifiStationOnEapol(WIFI_STATION* station, const uint8_t source_bssid[6],
                        const uint8_t* eapol, size_t eapol_length) {
    if (!station || !source_bssid || !eapol ||
        station->state != WIFI_STATION_HANDSHAKE ||
        memcmp(source_bssid, station->selected_bss.bssid, 6) != 0)
        return false;

    uint8_t response[WPA2_EAPOL_MAX_FRAME];
    size_t response_length = 0;
    if (!Wpa2SupplicantProcessEapol(&station->supplicant, eapol,
                                    eapol_length, response, sizeof(response),
                                    &response_length)) {
        memset(response, 0, sizeof(response));
        return false;
    }
    if (response_length &&
        !station->radio.send_eapol(station->radio_context,
                                   station->selected_bss.bssid,
                                   response, response_length)) {
        memset(response, 0, sizeof(response));
        station_fail(station);
        if (station->radio.disconnect)
                station->radio.disconnect(station->radio_context);
        return false;
    }
    memset(response, 0, sizeof(response));

    if (station->supplicant.state == WPA2_SUPPLICANT_COMPLETE) {
        if (!WifiLwipInstallSupplicantKeys(&station->lwip,
                                          &station->supplicant)) {
            station_fail(station);
            if (station->radio.disconnect)
                station->radio.disconnect(station->radio_context);
            return false;
        }
        Wpa2SupplicantClear(&station->supplicant);
        wipe_credentials(station);
        WifiLwipSetAssociated(&station->lwip, true);
        if (dhcp_start(&station->netif) != ERR_OK) {
            station_fail(station);
            if (station->radio.disconnect)
                station->radio.disconnect(station->radio_context);
            return false;
        }
        station->state = WIFI_STATION_DHCP;
    }
    return true;
}

bool WifiStationOnProtectedData(WIFI_STATION* station,
                                const uint8_t* frame, size_t frame_length) {
    return station &&
           (station->state == WIFI_STATION_DHCP ||
            station->state == WIFI_STATION_ONLINE) &&
           station->netif_added &&
           WifiLwipInputFrame(&station->lwip, frame, frame_length);
}

void WifiStationPoll(WIFI_STATION* station) {
    if (!station || station->state != WIFI_STATION_DHCP ||
        !station->netif_added) return;
    if (dhcp_supplied_address(&station->netif))
        station->state = WIFI_STATION_ONLINE;
}

void WifiStationDisconnect(WIFI_STATION* station) {
    if (!station) return;
    bool was_active = station->state != WIFI_STATION_IDLE;
    if (station->netif_added) {
        dhcp_stop(&station->netif);
        WifiLwipClearKeys(&station->lwip);
        netif_remove(&station->netif);
        station->netif_added = false;
    }
    Wpa2SupplicantClear(&station->supplicant);
    wipe_credentials(station);
    memset(&station->selected_bss, 0, sizeof(station->selected_bss));
    station->scan_active = false;
    station->scan_count = 0;
    station->state = WIFI_STATION_IDLE;
    if (was_active && station->radio.disconnect)
        station->radio.disconnect(station->radio_context);
}

WIFI_STATION_STATE WifiStationGetState(const WIFI_STATION* station) {
    return station ? station->state : WIFI_STATION_FAILED;
}
