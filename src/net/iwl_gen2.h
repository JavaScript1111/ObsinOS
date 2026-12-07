#ifndef OBSINOS_IWL_GEN2_H
#define OBSINOS_IWL_GEN2_H

#include "../include/types.h"

/* AX200 (22000 family) Gen2 wire layouts. These mirror the relevant Linux
 * iwlwifi structures (iwl-fh.h and fw/api/cmdhdr.h) without importing their
 * Linux-only headers or APIs. Keep these packed layouts centralized: the DMA
 * ring builder and host-side vectors must use the same definitions. */
#define IWL_GEN2_TFD_SLOT_BYTES 256U
#define IWL_GEN2_TFD_MAX_TBS 25U
#define IWL_GEN2_CMD_QUEUE_ENTRIES 32U
/* UMAC scan requests carry sizeable channel/probe parameter blocks. Keep each
 * serialized command slot large enough for the bounded AX200 scan payload. */
#define IWL_GEN2_CMD_BUFFER_BYTES 2048U

typedef struct __attribute__((packed)) {
    uint16_t length_le;
    uint64_t address_le;
} IWL_GEN2_TB;

typedef struct __attribute__((packed)) {
    uint16_t num_tbs_le;
    IWL_GEN2_TB tb[IWL_GEN2_TFD_MAX_TBS];
    uint8_t padding[4];
} IWL_GEN2_TFD;

typedef struct __attribute__((packed)) {
    uint8_t command;
    uint8_t group;
    uint16_t sequence_le;
    uint16_t payload_length_le;
    uint8_t reserved;
    uint8_t version;
} IWL_GEN2_CMD_HEADER_WIDE;

_Static_assert(sizeof(IWL_GEN2_TB) == 10U, "AX200 Gen2 TB layout mismatch");
_Static_assert(sizeof(IWL_GEN2_TFD) == IWL_GEN2_TFD_SLOT_BYTES,
               "AX200 Gen2 TFD size mismatch");
_Static_assert(sizeof(IWL_GEN2_CMD_HEADER_WIDE) == 8U,
               "AX200 wide command header size mismatch");

#endif
