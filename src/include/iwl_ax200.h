#ifndef OBSINOS_IWL_AX200_H
#define OBSINOS_IWL_AX200_H

#include "types.h"
#include "pci.h"
#include "iwl_fw.h"

#define IWL_AX200_DEVICE_ID 0x2723U
#define IWL_AX200_VENDOR_ID 0x8086U
#define IWL_AX200_RX_RING_ENTRIES 256U
#define IWL_AX200_NOTIFICATION_QUEUE_DEPTH 16U
#define IWL_AX200_NOTIFICATION_DATA_MAX 512U
#define IWL_AX200_CMD_QUEUE_ENTRIES 32U
#define IWL_AX200_CMD_PAYLOAD_MAX 4092U /* one 4 KiB DMA buffer minus header */

typedef enum {
    IWL_AX200_DETACHED = 0,
    IWL_AX200_MAPPED,
    IWL_AX200_POWERED,
    IWL_AX200_FIRMWARE_STAGED,
    IWL_AX200_CONTEXT_READY,
    IWL_AX200_FIRMWARE_BOOTING,
    IWL_AX200_FIRMWARE_ALIVE_IRQ,
    IWL_AX200_FIRMWARE_ALIVE,
    IWL_AX200_FAILED
} IWL_AX200_STATE;

typedef struct {
    uint64_t physical;
    uint32_t page_count;
    uint32_t length;
    uint32_t device_address;
    uint32_t tlv_type;
} IWL_AX200_DMA_SECTION;

typedef struct __attribute__((packed)) {
    uint64_t umac_img[IWL_FW_MAX_SECTIONS];
    uint64_t lmac_img[IWL_FW_MAX_SECTIONS];
    uint64_t virtual_img[IWL_FW_MAX_SECTIONS];
} IWL_AX200_FW_DRAM_MAP;

typedef struct __attribute__((packed)) {
    uint64_t free_rbd_addr;
    uint64_t used_rbd_addr;
    uint64_t status_wr_ptr;
} IWL_AX200_RBD_CONFIG;

typedef struct __attribute__((packed)) {
    uint64_t cmd_queue_addr;
    uint8_t cmd_queue_size;
    uint8_t reserved[7];
} IWL_AX200_HCMD_CONFIG;

typedef struct __attribute__((packed)) {
    uint16_t mac_id;
    uint16_t version;
    uint16_t size_dwords;
    uint16_t reserved;
    uint32_t control_flags;
    uint32_t control_reserved;
    uint64_t reserved0;
    IWL_AX200_RBD_CONFIG rbd;
    IWL_AX200_HCMD_CONFIG hcmd;
    uint32_t reserved1[4];
    uint8_t dump_config[16];
    uint8_t early_debug_config[16];
    uint8_t pnvm_config[16];
    uint32_t reserved2[16];
    IWL_AX200_FW_DRAM_MAP dram;
    uint32_t reserved3[16];
} IWL_AX200_CONTEXT_INFO;

typedef struct {
    uint64_t physical;
    uint32_t page_count;
    uint32_t length;
} IWL_AX200_DMA_REGION;

typedef struct {
    uint8_t command;
    uint8_t group;
    uint16_t sequence;
    uint16_t payload_length;
    bool payload_truncated;
    uint8_t payload[IWL_AX200_NOTIFICATION_DATA_MAX];
} IWL_AX200_NOTIFICATION;

typedef struct {
    const PCI_DEVICE_INFO* pci;
    volatile uint32_t* registers;
    uint64_t bar_physical;
    uint32_t hardware_revision;
    bool rfkill_asserted;
    bool mac_powered;
    bool firmware_dma_staged;
    bool context_dma_prepared;
    bool runtime_context_prepared;
    bool firmware_alive_notification_valid;
    uint16_t rx_read_index;
    uint16_t rx_write_index;
    uint16_t rx_write_index_actual;
    uint16_t firmware_alive_status;
    uint32_t rx_notification_count;
    uint32_t rx_malformed_count;
    uint32_t rx_notification_dropped;
    uint8_t notification_head;
    uint8_t notification_tail;
    uint8_t notification_count;
    IWL_AX200_NOTIFICATION notifications[IWL_AX200_NOTIFICATION_QUEUE_DEPTH];
    uint8_t command_write_index;
    uint8_t command_inflight_count;
    bool command_inflight[IWL_AX200_CMD_QUEUE_ENTRIES];
    uint64_t firmware_boot_start_tick;
    IWL_AX200_STATE state;
    IWL_FW_INFO firmware;
    IWL_AX200_DMA_REGION rx_free_ring;
    IWL_AX200_DMA_REGION rx_used_ring;
    IWL_AX200_DMA_REGION rx_status;
    IWL_AX200_DMA_REGION rx_buffers;
    IWL_AX200_DMA_REGION command_queue;
    IWL_AX200_DMA_REGION command_data;
    IWL_AX200_DMA_REGION context_info_dma;
    IWL_AX200_DMA_SECTION runtime_dma[IWL_FW_MAX_SECTIONS];
    IWL_AX200_DMA_SECTION init_dma[IWL_FW_MAX_SECTIONS];
} IWL_AX200_DEVICE;

/* Map the AX200 PCIe CSR BAR and acquire PCI ownership without enabling bus
 * mastering. All MMIO accesses are bounded to the documented CSR window. */
bool IwlAx200Attach(IWL_AX200_DEVICE* device, const PCI_DEVICE_INFO* pci);

/* Reset/power up the MAC and obtain CSR/MAC clock access. Does not initialize
 * RX/TX DMA queues or start firmware. */
bool IwlAx200PowerUp(IWL_AX200_DEVICE* device);

/* Validate and parse the API-77 firmware module into bounded zero-copy views. */
bool IwlAx200StageFirmware(IWL_AX200_DEVICE* device,
                           const uint8_t* firmware, size_t firmware_size);
void IwlAx200ReleaseFirmwareDma(IWL_AX200_DEVICE* device);
/* Translate staged API-77 section DMA addresses to Linux Gen2 context-info order.
 * This builds metadata only; it does not publish the context to the device. */
bool IwlAx200BuildFirmwareDramMap(const IWL_AX200_DEVICE* device,
                                  bool runtime_image,
                                  IWL_AX200_FW_DRAM_MAP* map);
/* Build the Linux Gen2 context-info v1 image. Queue memory is caller-owned. */
bool IwlAx200BuildContextInfo(const IWL_AX200_DEVICE* device,
                              bool runtime_image,
                              const IWL_AX200_DMA_REGION* rx_free,
                              const IWL_AX200_DMA_REGION* rx_used,
                              const IWL_AX200_DMA_REGION* rx_status,
                              const IWL_AX200_DMA_REGION* command_queue,
                              IWL_AX200_CONTEXT_INFO* context);
/* Allocate and assemble DMA-safe Gen2 rings plus context-info, without
 * enabling bus mastering or starting firmware. */
bool IwlAx200PrepareContext(IWL_AX200_DEVICE* device, bool runtime_image);
void IwlAx200ReleaseContextDma(IWL_AX200_DEVICE* device);
/* Publish context-info and start the Gen2 firmware loader. Polling consumes
 * bounded RX completions and returns their buffers to the free ring. The
 * bounded host-command TFD submitter is separate from 802.11 data TX/RX. */
bool IwlAx200StartFirmware(IWL_AX200_DEVICE* device);
bool IwlAx200PollFirmware(IWL_AX200_DEVICE* device);
/* Submit a bounded host command through the Gen2 command TFD ring. Returns
 * its queue sequence; match that sequence in PopNotification() for the response.
 * This does not implement 802.11 data TX or command-specific initialization. */
bool IwlAx200SendCommand(IWL_AX200_DEVICE* device, uint8_t command,
                         uint8_t group, const void* payload,
                         size_t payload_length, uint16_t* sequence);
/* Read copied firmware RX events/command responses. */
bool IwlAx200PopNotification(IWL_AX200_DEVICE* device,
                              IWL_AX200_NOTIFICATION* notification);

uint32_t IwlAx200ReadCsr(const IWL_AX200_DEVICE* device, uint32_t offset);
IWL_AX200_STATE IwlAx200GetState(const IWL_AX200_DEVICE* device);

#endif
