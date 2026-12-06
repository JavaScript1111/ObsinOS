#ifndef OBSINOS_IWL_TX_H
#define OBSINOS_IWL_TX_H

#include "../include/types.h"

#define IWL_TX_CMD_V9_HEADER_BYTES 20U
#define IWL_TX_CMD_V9_MAX_FRAME_BYTES 2342U
#define IWL_TX_CMD_V9_MAX_BYTES \
    (IWL_TX_CMD_V9_HEADER_BYTES + IWL_TX_CMD_V9_MAX_FRAME_BYTES)
#define IWL_TX_CMD_V9_FLAGS_MASK 0x0000001FU
#define IWL_TX_FLAG_CMD_RATE (1U << 0)
#define IWL_TX_FLAG_ENCRYPT_DISABLE (1U << 1)
#define IWL_TX_FLAG_HIGH_PRIORITY (1U << 2)

#define IWL_TXQ_CONFIG_COMMAND_ID 0x17U
#define IWL_TXQ_CONFIG_GROUP_ID 0x01U
#define IWL_TXQ_CONFIG_ADD_OPERATION 0U
#define IWL_TXQ_CONFIG_ADD_BYTES 36U
#define IWL_TXQ_FLAG_TFD_SHORT_FORMAT (1U << 1)
#define IWL_TXQ_FLAG_ENABLE_QUEUE (1U << 0)
#define IWL_TXQ_MIN_ENTRIES 16U
#define IWL_TXQ_MAX_ENTRIES 4096U

/* Build SCD_QUEUE_CONFIG_CMD v3 ADD. The caller still owns the TX descriptor
 * ring and byte-count table and must submit this payload through host-command
 * transport, then process firmware's allocation response. */
bool IwlTxqBuildAddCommandV3(uint8_t* payload, size_t capacity,
                             uint32_t station_mask, uint8_t tid,
                             uint32_t queue_entries, uint32_t queue_flags,
                             uint64_t byte_count_dma,
                             uint64_t tfd_queue_dma);

/* AX200 TX_CMD v9 payload: 20-byte firmware header followed by the complete
 * 802.11 MPDU. This serializer does not enqueue or transmit the command. */
bool IwlTxBuildManagementCmdV9(uint8_t* payload, size_t capacity,
                               uint32_t tx_flags, uint32_t rate_n_flags,
                               const uint8_t* frame, size_t frame_length,
                               size_t* payload_length);

#endif
