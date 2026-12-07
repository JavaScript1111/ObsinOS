#ifndef OBSINOS_IWL_HCMD_H
#define OBSINOS_IWL_HCMD_H

#include "iwl_gen2.h"

#define IWL_HCMD_TFD_BYTES IWL_GEN2_TFD_SLOT_BYTES
#define IWL_HCMD_BUFFER_BYTES IWL_GEN2_CMD_BUFFER_BYTES
#define IWL_HCMD_HEADER_BYTES ((size_t)sizeof(IWL_GEN2_CMD_HEADER_WIDE))
#define IWL_HCMD_MAX_PAYLOAD (IWL_HCMD_BUFFER_BYTES - IWL_HCMD_HEADER_BYTES)
#define IWL_HCMD_QUEUE_ENTRIES IWL_GEN2_CMD_QUEUE_ENTRIES

/* Build the AX200 wide host-command header and its single-buffer Gen2 TFD.
 * The payload buffer's DMA address must be below 4 GiB and remain owned by the
 * caller until the matching firmware response is received. */
bool IwlHcmdBuild(uint8_t tfd[IWL_HCMD_TFD_BYTES],
                  uint8_t command_buffer[IWL_HCMD_BUFFER_BYTES],
                  uint64_t command_buffer_physical,
                  uint8_t queue_id, uint8_t ring_index,
                  uint8_t command_id, uint8_t group_id, uint8_t version,
                  const void* payload, size_t payload_length,
                  size_t* command_length, uint16_t* sequence);

#endif
