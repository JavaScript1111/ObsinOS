#ifndef OBSINOS_WIFI_MGMT_H
#define OBSINOS_WIFI_MGMT_H

#include "wifi_scan.h"

#define WIFI_MGMT_FRAME_MAX 512U

bool WifiBuildOpenSystemAuthRequest(const uint8_t station_mac[6],
                                    const uint8_t bssid[6],
                                    uint16_t sequence_number,
                                    uint8_t* frame, size_t capacity,
                                    size_t* frame_length);
bool WifiBuildWpa2AssociationRequest(const uint8_t station_mac[6],
                                     const WIFI_BSS_INFO* bss,
                                     uint16_t sequence_number,
                                     uint8_t* frame, size_t capacity,
                                     size_t* frame_length);
bool WifiParseOpenSystemAuthResponse(const uint8_t* frame, size_t frame_length,
                                     const uint8_t station_mac[6],
                                     const uint8_t bssid[6]);
bool WifiParseAssociationResponse(const uint8_t* frame, size_t frame_length,
                                  const uint8_t station_mac[6],
                                  const uint8_t bssid[6],
                                  uint16_t* status_code, uint16_t* aid);

#endif
