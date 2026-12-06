#include "iwl_tx.h"
#include <string.h>

static void write_le16(uint8_t* bytes, uint16_t value) {
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
}

static void write_le32(uint8_t* bytes, uint32_t value) {
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
    bytes[2] = (uint8_t)(value >> 16);
    bytes[3] = (uint8_t)(value >> 24);
}

static void write_le64(uint8_t* bytes, uint64_t value) {
    for (unsigned i = 0; i < 8; ++i)
        bytes[i] = (uint8_t)(value >> (i * 8U));
}

static bool is_power_of_two(uint32_t value) {
    return value != 0 && (value & (value - 1U)) == 0;
}

bool IwlTxqBuildAddCommandV3(uint8_t* payload, size_t capacity,
                             uint32_t station_mask, uint8_t tid,
                             uint32_t queue_entries, uint32_t queue_flags,
                             uint64_t byte_count_dma,
                             uint64_t tfd_queue_dma) {
    if (!payload || capacity < IWL_TXQ_CONFIG_ADD_BYTES || station_mask == 0 ||
        tid > 15U ||
        (queue_flags & ~(uint32_t)IWL_TXQ_FLAG_TFD_SHORT_FORMAT) != 0 ||
        queue_entries < IWL_TXQ_MIN_ENTRIES ||
        queue_entries > IWL_TXQ_MAX_ENTRIES ||
        !is_power_of_two(queue_entries) || byte_count_dma == 0 ||
        tfd_queue_dma == 0)
        return false;

    memset(payload, 0, IWL_TXQ_CONFIG_ADD_BYTES);
    write_le32(payload, IWL_TXQ_CONFIG_ADD_OPERATION);
    write_le32(payload + 4U, station_mask);
    payload[8] = tid;
    /* Reserved bytes 9..11 remain zero. */
    write_le32(payload + 12U, queue_flags);
    /* Linux TFD_QUEUE_CB_SIZE(entries) = ilog2(entries) - 3. */
    uint32_t cb_size = 0;
    for (uint32_t n = queue_entries; n > 1U; n >>= 1U) ++cb_size;
    cb_size -= 3U;
    write_le32(payload + 16U, cb_size);
    write_le64(payload + 20U, byte_count_dma);
    write_le64(payload + 28U, tfd_queue_dma);
    return true;
}

bool IwlTxBuildManagementCmdV9(uint8_t* payload, size_t capacity,
                               uint32_t tx_flags, uint32_t rate_n_flags,
                               const uint8_t* frame, size_t frame_length,
                               size_t* payload_length) {
    if (payload_length) *payload_length = 0;
    if (!payload || !frame || !payload_length || frame_length < 24U ||
        frame_length > IWL_TX_CMD_V9_MAX_FRAME_BYTES ||
        (frame[0] & 0x0CU) != 0 ||
        (tx_flags & ~IWL_TX_CMD_V9_FLAGS_MASK) != 0 ||
        capacity < IWL_TX_CMD_V9_HEADER_BYTES + frame_length)
        return false;

    memset(payload, 0, IWL_TX_CMD_V9_HEADER_BYTES);
    write_le16(payload, (uint16_t)frame_length);
    /* offload_assist at +2 remains zero for these management frames. */
    write_le32(payload + 4U, tx_flags);
    /* DRAM security info at +8..+15 stays zero for unencrypted management. */
    write_le32(payload + 16U, rate_n_flags);
    memcpy(payload + IWL_TX_CMD_V9_HEADER_BYTES, frame, frame_length);
    *payload_length = IWL_TX_CMD_V9_HEADER_BYTES + frame_length;
    return true;
}
