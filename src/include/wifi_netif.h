#ifndef OBSINOS_WIFI_NETIF_H
#define OBSINOS_WIFI_NETIF_H

#include "types.h"

#define WIFI_ETHERNET_HEADER_LEN 14U
#define WIFI_80211_MAC_HEADER_MAX 36U
#define WIFI_ETHERNET_MTU 1500U

/* Translate an authenticated/decrypted infrastructure From-DS data frame
 * carrying RFC 1042 LLC/SNAP into an Ethernet-II frame. Caller validates peer,
 * CCMP replay state, and clears the Protected bit only after successful CCMP
 * authentication/decryption. Fragment reassembly is not implemented. */
bool Wifi80211ToEthernet(const uint8_t* frame, size_t frame_len,
                         uint8_t* ethernet, size_t ethernet_capacity,
                         size_t* ethernet_len);

/* Build an infrastructure To-DS data frame body from an Ethernet-II frame.
 * The result contains a plaintext 802.11 MAC header plus LLC/SNAP and payload;
 * protect it with Wpa2CcmpEncrypt before radio transmission on WPA2 networks. */
bool WifiEthernetTo80211(const uint8_t* ethernet, size_t ethernet_len,
                         const uint8_t station_mac[6], const uint8_t bssid[6],
                         uint8_t* frame, size_t frame_capacity, size_t* frame_len);

#endif
