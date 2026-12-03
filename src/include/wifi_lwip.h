#ifndef OBSINOS_WIFI_LWIP_H
#define OBSINOS_WIFI_LWIP_H

#include "wpa2.h"
#include "lwip/netif.h"

typedef bool (*WIFI_RADIO_TX_CALLBACK)(void* context,
                                       const uint8_t* frame, size_t length);

typedef struct {
    struct netif* netif;
    uint8_t station_mac[6];
    uint8_t bssid[6];
    uint8_t pairwise_tk[16];
    uint8_t group_gtk[16];
    uint8_t group_key_id;
    uint64_t tx_packet_number;
    WPA2_REPLAY_STATE pairwise_replay[16];
    WPA2_REPLAY_STATE group_replay[16];
    WIFI_RADIO_TX_CALLBACK radio_tx;
    void* radio_context;
    bool keys_ready;
    bool associated;
    bool initialized;
} WIFI_LWIP_INTERFACE;

/* Create a lwIP Ethernet netif backed by a secured 802.11 station link.
 * Radio TX is provided by the device driver; link remains down until the
 * caller reports association and installs WPA2 keys. DHCP is started by caller. */
bool WifiLwipAdd(WIFI_LWIP_INTERFACE* interface_state, struct netif* netif,
                 const uint8_t station_mac[6], const uint8_t bssid[6],
                 WIFI_RADIO_TX_CALLBACK radio_tx, void* radio_context);
bool WifiLwipInstallKeys(WIFI_LWIP_INTERFACE* interface_state,
                         const uint8_t temporal_key[16],
                         const uint8_t group_key[16], uint8_t group_key_id);
bool WifiLwipInstallSupplicantKeys(WIFI_LWIP_INTERFACE* interface_state,
                                   const WPA2_SUPPLICANT* supplicant);
void WifiLwipSetAssociated(WIFI_LWIP_INTERFACE* interface_state, bool associated);
/* Called by the radio RX path with a complete encrypted 802.11 data MPDU. */
bool WifiLwipInputFrame(WIFI_LWIP_INTERFACE* interface_state,
                        const uint8_t* encrypted_frame, size_t frame_len);
void WifiLwipClearKeys(WIFI_LWIP_INTERFACE* interface_state);

#endif
