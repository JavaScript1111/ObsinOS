#ifndef OBSINOS_WIFI_STATION_H
#define OBSINOS_WIFI_STATION_H

#include "wifi_scan.h"
#include "wifi_mgmt.h"
#include "wifi_lwip.h"

#define WIFI_STATION_MAX_BSS 24U
#define WIFI_STATION_PASSPHRASE_MAX 63U

typedef enum {
    WIFI_STATION_IDLE = 0,
    WIFI_STATION_SCANNING,
    WIFI_STATION_AUTHENTICATING,
    WIFI_STATION_ASSOCIATING,
    WIFI_STATION_HANDSHAKE,
    WIFI_STATION_DHCP,
    WIFI_STATION_ONLINE,
    WIFI_STATION_FAILED
} WIFI_STATION_STATE;

typedef struct {
    bool (*start_scan)(void* context);
    bool (*associate)(void* context, const WIFI_BSS_INFO* bss);
    bool (*send_management_frame)(void* context, const uint8_t* frame,
                                 size_t length);
    bool (*send_eapol)(void* context, const uint8_t bssid[6],
                       const uint8_t* eapol, size_t length);
    WIFI_RADIO_TX_CALLBACK send_protected_data;
    void (*disconnect)(void* context);
} WIFI_STATION_RADIO_OPS;

typedef struct {
    WIFI_BSS_INFO bss;
    int8_t rssi_dbm;
} WIFI_STATION_SCAN_RESULT;

typedef struct WIFI_STATION {
    WIFI_STATION_RADIO_OPS radio;
    void* radio_context;
    uint8_t station_mac[6];
    WIFI_STATION_SCAN_RESULT scan_results[WIFI_STATION_MAX_BSS];
    uint8_t scan_count;
    WIFI_BSS_INFO selected_bss;
    uint16_t management_sequence;
    uint16_t association_id;
    uint8_t ssid[WIFI_SSID_MAX_LEN];
    uint8_t ssid_length;
    uint8_t passphrase[WIFI_STATION_PASSPHRASE_MAX];
    uint8_t passphrase_length;
    WPA2_SUPPLICANT supplicant;
    WIFI_LWIP_INTERFACE lwip;
    struct netif netif;
    WIFI_STATION_STATE state;
    bool scan_active;
    bool netif_added;
} WIFI_STATION;

bool WifiStationInit(WIFI_STATION* station, const uint8_t station_mac[6],
                     const WIFI_STATION_RADIO_OPS* radio, void* radio_context);
bool WifiStationStartScan(WIFI_STATION* station);
bool WifiStationOnBeacon(WIFI_STATION* station, const uint8_t* frame,
                         size_t length, int8_t rssi_dbm);
bool WifiStationOnBssResult(WIFI_STATION* station, const WIFI_BSS_INFO* bss,
                            int8_t rssi_dbm);
bool WifiStationImportScanResults(WIFI_STATION* station,
                                  const WIFI_STATION_SCAN_RESULT* results,
                                  size_t result_count, bool success);
void WifiStationOnScanComplete(WIFI_STATION* station, bool success);
/* Starts association to the strongest cached WPA2-PSK/CCMP BSS with this SSID.
 * Credentials stay in RAM only and are cleared after the EAPOL handshake. */
bool WifiStationConnect(WIFI_STATION* station, const uint8_t* ssid,
                        size_t ssid_length, const uint8_t* passphrase,
                        size_t passphrase_length);
void WifiStationOnScanComplete(WIFI_STATION* station, bool success);
void WifiStationOnAssociationComplete(WIFI_STATION* station, bool success);
/* Consume matching Open System Authentication and Association responses. */
bool WifiStationOnManagementFrame(WIFI_STATION* station,
                                 const uint8_t* frame, size_t frame_length);
/* RX glue must verify the source/BSSID and pass only the EAPOL payload. */
bool WifiStationOnEapol(WIFI_STATION* station, const uint8_t source_bssid[6],
                        const uint8_t* eapol, size_t eapol_length);
bool WifiStationOnProtectedData(WIFI_STATION* station,
                                const uint8_t* frame, size_t frame_length);
void WifiStationPoll(WIFI_STATION* station);
void WifiStationDisconnect(WIFI_STATION* station);
WIFI_STATION_STATE WifiStationGetState(const WIFI_STATION* station);

#endif
