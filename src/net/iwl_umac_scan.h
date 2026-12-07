#ifndef OBSINOS_IWL_UMAC_SCAN_H
#define OBSINOS_IWL_UMAC_SCAN_H

#include "../include/types.h"
#include "../include/wifi_scan.h"
#include "iwl_hcmd.h"

#define IWL_UMAC_SCAN_CONFIG_V5_BYTES 12U
#define IWL_UMAC_SCAN_V12_CHANNEL_COUNT 13U
#define IWL_UMAC_SCAN_V12_PAYLOAD_BYTES 1956U
#define IWL_UMAC_SCAN_UID_PASSIVE_DISCOVERY 0U

/* Reduced scan configuration (SCAN_CFG_CMD v5), copied into a host command. */
bool IwlUmacScanBuildConfigV5(uint8_t* payload, size_t capacity,
                              uint32_t tx_antennas, uint32_t rx_antennas,
                              size_t* payload_length);

/* Build a single-pass passive 2.4 GHz scan request (SCAN_REQ_UMAC v12).
 * It transmits no probe requests and covers channels 1 through 13. */
bool IwlUmacScanBuildPassiveRequestV12(uint8_t* payload, size_t capacity,
                                       uint32_t uid, size_t* payload_length);

/* Decode a Gen2 RX_MPDU v1 notification payload, validate its descriptor CRC,
 * bounds-check the frame, and parse a Beacon/Probe Response BSS. */
bool IwlUmacScanExtractRxMpduV1(const volatile uint8_t* payload,
                                size_t payload_length, uint8_t* frame,
                                size_t frame_capacity, size_t* frame_length,
                                int8_t* rssi_dbm);
bool IwlUmacScanParseRxMpduV1(const volatile uint8_t* payload,
                              size_t payload_length, WIFI_BSS_INFO* bss,
                              int8_t* rssi_dbm);

#endif
