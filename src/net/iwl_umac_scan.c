#include "iwl_umac_scan.h"
#include "../include/rtl.h"

#define SCAN_REQ_UMAC_V12_MAX_CHANNELS 67U
#define SCAN_PROBE_BUFFER_BYTES 512U
#define SCAN_PROBE_OPTION_MAX 20U
#define SCAN_SHORT_SSID_MAX 8U
#define SCAN_BSSID_MAX 16U
#define SCAN_BAND_2GHZ 0U
#define SCAN_GENERAL_PASS_ALL (1U << 1)
#define SCAN_GENERAL_FORCE_PASSIVE (1U << 11)
#define RX_MPDU_RESULT_PREFIX_BYTES 4U
#define RX_MPDU_DESC_SIZE_V1 48U
#define RX_MPDU_FRAME_OFFSET_V1 \
    (RX_MPDU_RESULT_PREFIX_BYTES + RX_MPDU_DESC_SIZE_V1)
#define RX_MPDU_STATUS_OFFSET (RX_MPDU_RESULT_PREFIX_BYTES + 16U)
#define RX_MPDU_ENERGY_A_OFFSET (RX_MPDU_RESULT_PREFIX_BYTES + 32U)
#define RX_MPDU_ENERGY_B_OFFSET (RX_MPDU_ENERGY_A_OFFSET + 1U)
#define RX_MPDU_STATUS_CRC_OK (1U << 0)
#define RX_MPDU_MAX_FRAME_BYTES 2304U

struct __attribute__((packed)) iwl_scan_schedule {
    uint16_t interval_le;
    uint8_t iter_count;
    uint8_t reserved;
};

struct __attribute__((packed)) iwl_scan_probe_segment {
    uint16_t offset_le;
    uint16_t length_le;
};

struct __attribute__((packed)) iwl_scan_probe_request_v2 {
    struct iwl_scan_probe_segment mac_header;
    struct iwl_scan_probe_segment band_data[3];
    struct iwl_scan_probe_segment common_data;
    uint8_t data[SCAN_PROBE_BUFFER_BYTES];
};

struct __attribute__((packed)) iwl_scan_ssid_ie {
    uint8_t id;
    uint8_t length;
    uint8_t ssid[32];
};

struct __attribute__((packed)) iwl_scan_channel_config {
    uint32_t flags_le;
    uint8_t channel;
    uint8_t band;
    uint8_t iter_count;
    uint8_t iter_interval;
};

struct __attribute__((packed)) iwl_scan_general_v12 {
    uint16_t flags_le;
    uint8_t reserved;
    uint8_t scan_start_mac_id;
    uint8_t active_dwell[2];
    uint8_t adwell_default_2g;
    uint8_t adwell_default_5g;
    uint8_t adwell_default_social;
    uint8_t flags2;
    uint16_t adwell_max_budget_le;
    uint32_t max_out_of_time_le[2];
    uint32_t suspend_time_le[2];
    uint32_t scan_priority_le;
    uint8_t passive_dwell[2];
    uint8_t num_of_fragments[2];
};

struct __attribute__((packed)) iwl_scan_channel_params_v4 {
    uint8_t flags;
    uint8_t count;
    uint8_t num_of_aps_override;
    uint8_t reserved;
    struct iwl_scan_channel_config channel_config[SCAN_REQ_UMAC_V12_MAX_CHANNELS];
    uint8_t adaptive_dwell_bitmap[16];
};

struct __attribute__((packed)) iwl_scan_periodic_params {
    struct iwl_scan_schedule schedule[2];
    uint16_t delay_le;
    uint16_t reserved;
};

struct __attribute__((packed)) iwl_scan_probe_params_v3 {
    struct iwl_scan_probe_request_v2 preq;
    uint8_t ssid_count;
    uint8_t short_ssid_count;
    uint8_t bssid_count;
    uint8_t reserved;
    struct iwl_scan_ssid_ie direct_scan[SCAN_PROBE_OPTION_MAX];
    uint32_t short_ssid[SCAN_SHORT_SSID_MAX];
    uint8_t bssid[SCAN_BSSID_MAX][6];
};

struct __attribute__((packed)) iwl_scan_request_v12 {
    uint32_t uid_le;
    uint32_t out_of_channel_priority_le;
    struct iwl_scan_general_v12 general;
    struct iwl_scan_channel_params_v4 channels;
    struct iwl_scan_periodic_params periodic;
    struct iwl_scan_probe_params_v3 probe;
};

_Static_assert(sizeof(struct iwl_scan_request_v12) == IWL_UMAC_SCAN_V12_PAYLOAD_BYTES,
               "Linux SCAN_REQ_UMAC v12 payload layout mismatch");
_Static_assert(sizeof(struct iwl_scan_request_v12) <= IWL_HCMD_MAX_PAYLOAD,
               "UMAC scan request exceeds the bounded host-command slot");

static uint16_t read_volatile_le16(const volatile uint8_t* in) {
    return (uint16_t)in[0] | (uint16_t)((uint16_t)in[1] << 8);
}

static uint32_t read_volatile_le32(const volatile uint8_t* in) {
    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) |
           ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
}

static void write_le16(uint8_t* out, uint16_t value) {
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
}

static void write_le32(uint8_t* out, uint32_t value) {
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
    out[2] = (uint8_t)(value >> 16);
    out[3] = (uint8_t)(value >> 24);
}

bool IwlUmacScanBuildConfigV5(uint8_t* payload, size_t capacity,
                              uint32_t tx_antennas, uint32_t rx_antennas,
                              size_t* payload_length) {
    if (payload_length) *payload_length = 0;
    if (!payload || !payload_length || capacity < IWL_UMAC_SCAN_CONFIG_V5_BYTES ||
        tx_antennas == 0 || rx_antennas == 0 ||
        (tx_antennas & ~0xFU) != 0 || (rx_antennas & ~0xFU) != 0)
        return false;

    memset(payload, 0, IWL_UMAC_SCAN_CONFIG_V5_BYTES);
    write_le32(payload + 4U, tx_antennas);
    write_le32(payload + 8U, rx_antennas);
    *payload_length = IWL_UMAC_SCAN_CONFIG_V5_BYTES;
    return true;
}

bool IwlUmacScanBuildPassiveRequestV12(uint8_t* payload, size_t capacity,
                                       uint32_t uid, size_t* payload_length) {
    if (payload_length) *payload_length = 0;
    if (!payload || !payload_length ||
        capacity < sizeof(struct iwl_scan_request_v12) || uid > 0xFFFFU)
        return false;

    memset(payload, 0, sizeof(struct iwl_scan_request_v12));
    struct iwl_scan_request_v12* request =
        (struct iwl_scan_request_v12*)payload;
    write_le32((uint8_t*)&request->uid_le, uid);
    write_le32((uint8_t*)&request->out_of_channel_priority_le, 0);

    /* Pass every received BSS frame to the host while forcing passive scan. */
    write_le16((uint8_t*)&request->general.flags_le,
               SCAN_GENERAL_PASS_ALL | SCAN_GENERAL_FORCE_PASSIVE);
    request->general.passive_dwell[0] = 110U;
    request->general.passive_dwell[1] = 110U;
    request->channels.count = IWL_UMAC_SCAN_V12_CHANNEL_COUNT;

    for (uint8_t i = 0; i < IWL_UMAC_SCAN_V12_CHANNEL_COUNT; ++i) {
        struct iwl_scan_channel_config* channel =
            &request->channels.channel_config[i];
        channel->channel = (uint8_t)(i + 1U);
        channel->band = SCAN_BAND_2GHZ;
        channel->iter_count = 1;
        channel->iter_interval = 0;
    }

    *payload_length = sizeof(*request);
    return true;
}

bool IwlUmacScanExtractRxMpduV1(const volatile uint8_t* payload,
                                size_t payload_length, uint8_t* frame,
                                size_t frame_capacity, size_t* frame_length,
                                int8_t* rssi_dbm) {
    if (frame_length) *frame_length = 0;
    if (!payload || !frame || !frame_length || !rssi_dbm ||
        payload_length < RX_MPDU_FRAME_OFFSET_V1)
        return false;

    uint16_t mpdu_length = read_volatile_le16(
        payload + RX_MPDU_RESULT_PREFIX_BYTES);
    uint32_t status = read_volatile_le32(payload + RX_MPDU_STATUS_OFFSET);
    if ((status & RX_MPDU_STATUS_CRC_OK) == 0 || mpdu_length < 24U ||
        mpdu_length > RX_MPDU_MAX_FRAME_BYTES || mpdu_length > frame_capacity ||
        (size_t)RX_MPDU_FRAME_OFFSET_V1 + mpdu_length > payload_length)
        return false;

    for (uint16_t i = 0; i < mpdu_length; ++i)
        frame[i] = payload[RX_MPDU_FRAME_OFFSET_V1 + i];

    uint8_t energy_a = payload[RX_MPDU_ENERGY_A_OFFSET];
    uint8_t energy_b = payload[RX_MPDU_ENERGY_B_OFFSET];
    int signal_a = energy_a ? -(int)energy_a : -127;
    int signal_b = energy_b ? -(int)energy_b : -127;
    *frame_length = mpdu_length;
    *rssi_dbm = (int8_t)(signal_a > signal_b ? signal_a : signal_b);
    return true;
}

bool IwlUmacScanParseRxMpduV1(const volatile uint8_t* payload,
                              size_t payload_length, WIFI_BSS_INFO* bss,
                              int8_t* rssi_dbm) {
    if (!bss || !rssi_dbm) return false;
    uint8_t frame[RX_MPDU_MAX_FRAME_BYTES];
    size_t frame_length = 0;
    int8_t rssi = -127;
    if (!IwlUmacScanExtractRxMpduV1(payload, payload_length, frame,
                                    sizeof(frame), &frame_length, &rssi))
        return false;
    WIFI_BSS_INFO parsed;
    if (!WifiParseBssFrame(frame, frame_length, &parsed)) return false;
    *bss = parsed;
    *rssi_dbm = rssi;
    return true;
}
