#ifndef OBSINOS_IWL_AX200_H
#define OBSINOS_IWL_AX200_H

#include "types.h"
#include "pci.h"
#include "iwl_fw.h"
#include "wifi_scan.h"
#include "../net/iwl_gen2.h"

#define IWL_AX200_DEVICE_ID 0x2723U
#define IWL_AX200_VENDOR_ID 0x8086U
#define IWL_AX200_RX_RING_ENTRIES 256U
#define IWL_AX200_NOTIFICATION_QUEUE_DEPTH 16U
#define IWL_AX200_NOTIFICATION_DATA_MAX 1024U
#define IWL_AX200_NVM_SECTION_COUNT 13U
#define IWL_AX200_NVM_SECTION_MAX 8192U
#define IWL_AX200_TX_QUEUE_ENTRIES 16U
#define IWL_AX200_TX_QUEUE_ID_LIMIT 512U

typedef enum {
    IWL_AX200_NVM_IDLE = 0,
    IWL_AX200_NVM_INIT_CFG_SEND,
    IWL_AX200_NVM_INIT_CFG_WAIT,
    IWL_AX200_NVM_READ_SEND,
    IWL_AX200_NVM_READ_WAIT,
    IWL_AX200_NVM_COMPLETE_SEND,
    IWL_AX200_NVM_COMPLETE_WAIT,
    IWL_AX200_NVM_PHY_CFG_SEND,
    IWL_AX200_NVM_PHY_CFG_WAIT,
    IWL_AX200_NVM_INIT_COMPLETE_WAIT,
    IWL_AX200_NVM_READY,
    IWL_AX200_NVM_FAILED
} IWL_AX200_NVM_STATE;

typedef enum {
    IWL_AX200_SCAN_IDLE = 0,
    IWL_AX200_SCAN_CONFIG_WAIT,
    IWL_AX200_SCAN_REQUEST_WAIT,
    IWL_AX200_SCAN_ACTIVE,
    IWL_AX200_SCAN_COMPLETE,
    IWL_AX200_SCAN_FAILED
} IWL_AX200_SCAN_STATE;

typedef struct {
    WIFI_BSS_INFO bss;
    int8_t rssi_dbm;
} IWL_AX200_BSS_RESULT;

#define IWL_AX200_SCAN_RESULT_LIMIT 24U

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
    IWL_GEN2_TFD descriptors[IWL_GEN2_CMD_QUEUE_ENTRIES];
    uint8_t command_buffers[IWL_GEN2_CMD_QUEUE_ENTRIES][IWL_GEN2_CMD_BUFFER_BYTES];
} IWL_AX200_HOST_CMD_RING;

_Static_assert(sizeof(IWL_AX200_HOST_CMD_RING) ==
                   IWL_GEN2_CMD_QUEUE_ENTRIES *
                       (IWL_GEN2_TFD_SLOT_BYTES + IWL_GEN2_CMD_BUFFER_BYTES),
               "AX200 host command DMA ring layout mismatch");

typedef void (*IWL_AX200_RX_FRAME_CALLBACK)(void* context,
                                           const uint8_t* frame,
                                           size_t frame_length,
                                           int8_t rssi_dbm);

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
    bool init_complete_notification_valid;
    uint16_t rx_read_index;
    uint16_t rx_write_index;
    uint16_t rx_write_index_actual;
    uint16_t firmware_alive_status;
    uint16_t command_sequence_pending;
    uint8_t command_write_index;
    bool command_pending;
    bool command_response_ready;
    IWL_AX200_NOTIFICATION command_response;
    uint64_t command_deadline_tick;
    IWL_AX200_NVM_STATE nvm_state;
    IWL_AX200_SCAN_STATE scan_state;
    uint16_t scan_command_sequence;
    uint32_t scan_uid;
    uint8_t scan_complete_status;
    bool scan_complete_notification_valid;
    uint8_t scan_result_count;
    IWL_AX200_BSS_RESULT scan_results[IWL_AX200_SCAN_RESULT_LIMIT];
    IWL_AX200_RX_FRAME_CALLBACK rx_frame_callback;
    void* rx_frame_context;
    uint8_t nvm_section;
    uint16_t nvm_offset;
    uint16_t nvm_command_sequence;
    uint16_t nvm_section_lengths[IWL_AX200_NVM_SECTION_COUNT];
    uint8_t nvm_sections[IWL_AX200_NVM_SECTION_COUNT][IWL_AX200_NVM_SECTION_MAX];
    uint32_t rx_notification_count;
    uint32_t rx_malformed_count;
    uint32_t rx_notification_dropped;
    uint8_t notification_head;
    uint8_t notification_tail;
    uint8_t notification_count;
    IWL_AX200_NOTIFICATION notifications[IWL_AX200_NOTIFICATION_QUEUE_DEPTH];
    uint64_t firmware_boot_start_tick;
    IWL_AX200_STATE state;
    IWL_FW_INFO firmware;
    IWL_AX200_DMA_REGION rx_free_ring;
    IWL_AX200_DMA_REGION rx_used_ring;
    IWL_AX200_DMA_REGION rx_status;
    IWL_AX200_DMA_REGION rx_buffers;
    IWL_AX200_DMA_REGION command_queue;
    IWL_AX200_DMA_REGION tx_queue_tfd;
    IWL_AX200_DMA_REGION tx_queue_byte_count;
    IWL_AX200_DMA_REGION context_info_dma;
    bool tx_queue_alloc_pending;
    bool tx_queue_allocated;
    bool tx_queue_alloc_failed;
    uint16_t tx_queue_command_sequence;
    uint16_t tx_queue_id;
    uint16_t tx_queue_write_pointer;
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
 * bounded RX completions and returns their buffers to the free ring. Firmware
 * 802.11 frame transmission and receive-data delivery remain unfinished. */
bool IwlAx200StartFirmware(IWL_AX200_DEVICE* device);
bool IwlAx200PollFirmware(IWL_AX200_DEVICE* device);
/* Read copied firmware RX events; RX descriptor recycling is independent of
 * this bounded software notification queue. */
bool IwlAx200PopNotification(IWL_AX200_DEVICE* device,
                              IWL_AX200_NOTIFICATION* notification);
/* Submit one bounded firmware host command. This minimal transport permits one
 * outstanding command and retires it on the matching firmware notification. */
bool IwlAx200SubmitHostCommand(IWL_AX200_DEVICE* device,
                                uint8_t command_id, uint8_t group_id,
                                uint8_t version, const void* payload,
                                size_t payload_length, uint16_t* sequence);
bool IwlAx200TakeHostCommandResponse(IWL_AX200_DEVICE* device,
                                      uint16_t sequence,
                                      IWL_AX200_NOTIFICATION* response);
/* Allocate DMA backing for a single 16-entry management TX queue and send its
 * SCD_QUEUE_CONFIG_CMD v3 ADD request. The caller must supply a valid firmware
 * command version and station mask; this does not yet transmit MPDUs. */
bool IwlAx200StartManagementTxQueue(IWL_AX200_DEVICE* device,
                                     uint32_t station_mask, uint8_t tid,
                                     uint8_t command_version,
                                     uint16_t* sequence);
/* Consume the matching SCD queue-allocation response and retain the firmware
 * assigned queue ID/write pointer. DMA stays pinned on malformed/error replies. */
bool IwlAx200CompleteManagementTxQueue(IWL_AX200_DEVICE* device,
                                        uint16_t sequence);
/* Poll the bounded firmware NVM-cache read sequence after INIT ALIVE. */
void IwlAx200ServiceNvmInit(IWL_AX200_DEVICE* device);
bool IwlAx200GetNvmSection(const IWL_AX200_DEVICE* device, uint8_t section,
                           const uint8_t** data, size_t* length);
/* Start one passive 2.4 GHz scan; firmware must advertise scan-cfg v5 and
 * UMAC scan-request v12. Results are bounded and available via indexed copy. */
bool IwlAx200StartPassiveScan(IWL_AX200_DEVICE* device);
void IwlAx200ServiceScan(IWL_AX200_DEVICE* device);
void IwlAx200SetRxFrameCallback(IWL_AX200_DEVICE* device,
                                IWL_AX200_RX_FRAME_CALLBACK callback,
                                void* context);
IWL_AX200_SCAN_STATE IwlAx200GetScanState(const IWL_AX200_DEVICE* device);
size_t IwlAx200GetScanResultCount(const IWL_AX200_DEVICE* device);
bool IwlAx200GetScanResult(const IWL_AX200_DEVICE* device, size_t index,
                           IWL_AX200_BSS_RESULT* result);

uint32_t IwlAx200ReadCsr(const IWL_AX200_DEVICE* device, uint32_t offset);
IWL_AX200_STATE IwlAx200GetState(const IWL_AX200_DEVICE* device);

#endif
