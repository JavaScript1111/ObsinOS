#include "iwl_hcmd.h"
#include "../include/rtl.h"

#define IWL_HCMD_DMA_LIMIT 0x100000000ULL
#define IWL_HCMD_MAX_QUEUE_ID 31U

static void write_le16(uint8_t* out, uint16_t value) {
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
}

static void write_le64(uint8_t* out, uint64_t value) {
    for (unsigned i = 0; i < 8; ++i) out[i] = (uint8_t)(value >> (i * 8U));
}

bool IwlHcmdBuild(uint8_t tfd_bytes[IWL_HCMD_TFD_BYTES],
                  uint8_t command_bytes[IWL_HCMD_BUFFER_BYTES],
                  uint64_t command_buffer_physical,
                  uint8_t queue_id, uint8_t ring_index,
                  uint8_t command_id, uint8_t group_id, uint8_t version,
                  const void* payload, size_t payload_length,
                  size_t* command_length, uint16_t* sequence) {
    if (command_length) *command_length = 0;
    if (sequence) *sequence = 0;
    if (!tfd_bytes || !command_bytes || !command_length || !sequence ||
        (!payload && payload_length != 0) ||
        queue_id > IWL_HCMD_MAX_QUEUE_ID ||
        ring_index >= IWL_HCMD_QUEUE_ENTRIES ||
        payload_length > IWL_HCMD_MAX_PAYLOAD ||
        payload_length > UINT16_MAX ||
        command_buffer_physical >= IWL_HCMD_DMA_LIMIT ||
        command_buffer_physical > IWL_HCMD_DMA_LIMIT - IWL_HCMD_BUFFER_BYTES)
        return false;

    const size_t header_size = sizeof(IWL_GEN2_CMD_HEADER_WIDE);
    size_t total_length = header_size + payload_length;
    uint16_t command_sequence = (uint16_t)(((uint16_t)queue_id << 8) | ring_index);
    IWL_GEN2_TFD* tfd = (IWL_GEN2_TFD*)tfd_bytes;
    IWL_GEN2_CMD_HEADER_WIDE* header =
        (IWL_GEN2_CMD_HEADER_WIDE*)command_bytes;

    memset(tfd_bytes, 0, IWL_HCMD_TFD_BYTES);
    memset(command_bytes, 0, IWL_HCMD_BUFFER_BYTES);

    /* Linux iwlwifi's wide host-command header fields, expressed with the
     * freestanding kernel's own byte-order helpers. */
    header->command = command_id;
    header->group = group_id;
    write_le16((uint8_t*)&header->sequence_le, command_sequence);
    write_le16((uint8_t*)&header->payload_length_le, (uint16_t)payload_length);
    header->reserved = 0;
    header->version = version;
    if (payload_length)
        memcpy(command_bytes + header_size, payload, payload_length);

    /* Linux Gen2 TFD uses 25 ten-byte {length, 64-bit address} entries and
     * a four-byte tail pad. This MVP uses one contiguous TB per command. */
    write_le16((uint8_t*)&tfd->num_tbs_le, 1U);
    write_le16((uint8_t*)&tfd->tb[0].length_le, (uint16_t)total_length);
    write_le64((uint8_t*)&tfd->tb[0].address_le, command_buffer_physical);

    *command_length = total_length;
    *sequence = command_sequence;
    return true;
}
