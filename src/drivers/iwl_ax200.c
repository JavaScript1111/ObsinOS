#include "../include/iwl_ax200.h"
#include "../include/mm.h"
#include "../include/hal.h"
#include "../include/rtl.h"
#include "../net/iwl_hcmd.h"
#include "../net/iwl_umac_scan.h"
#include "../net/iwl_tx.h"

#define IWL_CSR_WINDOW_SIZE 0x2000U
#define IWL_CSR_RFH_Q0_FRBDCB_WIDX_TRG 0x1C80U
#define IWL_CSR_HW_IF_CONFIG_REG 0x000U
#define IWL_CSR_GP_CNTRL 0x024U
#define IWL_CSR_HW_REV 0x028U
#define IWL_CSR_GIO_REG 0x03CU
#define IWL_CSR_MBOX_SET_REG 0x088U
#define IWL_CSR_HBUS_TARG_WRPTR 0x060U
#define IWL_CSR_INT 0x008U
#define IWL_CSR_INT_MASK 0x00CU
#define IWL_CSR_CTXT_INFO_BA 0x040U
#define IWL_CSR_HBUS_TARG_PRPH_WADDR 0x444U
#define IWL_CSR_HBUS_TARG_PRPH_WDAT 0x44CU
#define IWL_CSR_GIO_CHICKEN_BITS 0x100U
#define IWL_CSR_DBG_HPET_MEM_REG 0x240U

#define IWL_HW_IF_PCI_OWN_SET 0x00400000U
#define IWL_HW_IF_HAP_WAKE 0x00080000U
#define IWL_HW_IF_WAKE_ME 0x08000000U
#define IWL_GP_MAC_CLOCK_READY 0x00000001U
#define IWL_GP_INIT_DONE 0x00000004U
#define IWL_GP_MAC_ACCESS_REQ 0x00000008U
#define IWL_GP_GOING_TO_SLEEP 0x00000010U
#define IWL_GP_RF_KILL 0x08000000U
#define IWL_INT_ALIVE (1U << 0)
#define IWL_INT_RF_KILL (1U << 7)
#define IWL_INT_SW_ERROR (1U << 25)
#define IWL_INT_HW_ERROR (1U << 29)
#define IWL_UREG_CPU_INIT_RUN 0x00A05C44U
#define IWL_MBOX_OS_ALIVE 0x00000020U
#define IWL_GIO_L0S_DISABLED 0x00000002U
#define IWL_GIO_L1A_NO_L0S_RX 0x00800000U
#define IWL_DBG_HPET_MEM_VALUE 0xFFFF0000U
#define IWL_PCI_COMMAND 0x04U
#define IWL_PCI_COMMAND_MEMORY 0x0002U
#define IWL_PCI_BAR_MEMORY_TYPE_MASK 0x00000006U
#define IWL_PCI_BAR_64BIT 0x00000004U
#define IWL_POLL_LIMIT 10000000U
#define IWL_FIRMWARE_ALIVE_TIMEOUT_MS 15000ULL
#define IWL_DMA_ADDRESS_LIMIT 0x100000000ULL
#define IWL_CONTEXT_INFO_TFD_FORMAT_LONG 0x0100U
#define IWL_CONTEXT_INFO_RB_SIZE_4K 0x4U
#define IWL_CONTEXT_INFO_RX_QUEUE_LOG2 8U
#define IWL_AX200_CMD_QUEUE_ENTRIES IWL_HCMD_QUEUE_ENTRIES
#define IWL_AX200_CMD_QUEUE_LOG2 5U
#define IWL_CONTEXT_INFO_CMD_QUEUE_SIZE_CB (IWL_AX200_CMD_QUEUE_LOG2 - 3U)
#define IWL_AX200_RX_FREE_DESC_BYTES (IWL_AX200_RX_RING_ENTRIES * 8U)
#define IWL_AX200_RX_USED_DESC_BYTES (IWL_AX200_RX_RING_ENTRIES * 4U)
#define IWL_AX200_RX_STATUS_BYTES 12U
#define IWL_AX200_CMD_TFD_BYTES (sizeof(((IWL_AX200_HOST_CMD_RING*)0)->descriptors))
#define IWL_AX200_CMD_BUFFER_BYTES (sizeof(((IWL_AX200_HOST_CMD_RING*)0)->command_buffers))
#define IWL_AX200_CMD_STORAGE_BYTES sizeof(IWL_AX200_HOST_CMD_RING)
#define IWL_HOST_COMMAND_TIMEOUT_MS 5000ULL
#define IWL_RX_FRAME_INVALID 0x55550000U
#define IWL_RX_FRAME_SIZE_MASK 0x00003FFFU
#define IWL_RX_FRAME_ALIGN 0x40U
#define IWL_RX_CPL_VID_MASK 0x00000FFFU
#define IWL_CMD_UCODE_ALIVE_NTFY 0x01U
#define IWL_ALIVE_STATUS_ERR 0xDEADU
#define IWL_ALIVE_STATUS_OK 0xCAFEU
#define IWL_ALIVE_FLAG_RFKILL 0x0001U
#define IWL_INIT_EXTENDED_CFG_CMD_ID 0x03U
#define IWL_INIT_EXTENDED_CFG_GROUP 0x00U
#define IWL_INIT_COMPLETE_NOTIFICATION_ID 0x04U
#define IWL_PHY_CONFIGURATION_CMD_ID 0x6AU
#define IWL_PHY_CONFIGURATION_GROUP 0x00U
#define IWL_SCAN_CFG_CMD_ID 0x0CU
#define IWL_SCAN_REQ_UMAC_CMD_ID 0x0DU
#define IWL_SCAN_GROUP 0x01U
#define IWL_SCAN_COMPLETE_NOTIFICATION_ID 0x0FU
#define IWL_RX_MPDU_NOTIFICATION_ID 0xC1U
#define IWL_SCAN_COMPLETE_STATUS_SUCCESS 1U
#define IWL_AX200_RX_FRAME_MAX_BYTES 2304U
#define IWL_INIT_EXTENDED_CFG_NVM_FLAG (1U << 1)
#define IWL_NVM_ACCESS_CMD_ID 0x88U
#define IWL_NVM_ACCESS_GROUP 0x0CU
#define IWL_NVM_ACCESS_COMPLETE_ID 0x00U
#define IWL_NVM_READ_CHUNK 512U
#define IWL_NVM_READ_SUCCESS 0U
#define IWL_NVM_READ_INVALID_ADDRESS 1U

static uint16_t iwl_read_le16(const volatile uint8_t* bytes);
static uint32_t iwl_read_le32(const volatile uint8_t* bytes);

_Static_assert(sizeof(IWL_AX200_CONTEXT_INFO) == 1792U,
               "Linux Gen2 context-info layout mismatch");
_Static_assert((1U << (IWL_CONTEXT_INFO_CMD_QUEUE_SIZE_CB + 3U)) ==
                   IWL_AX200_CMD_QUEUE_ENTRIES,
               "AX200 context command-ring depth does not match its DMA ring");

static void iwl_pause(void) {
    __asm__ volatile("pause" ::: "memory");
}

static bool iwl_wait_mask(IWL_AX200_DEVICE* device, uint32_t offset,
                          uint32_t mask, uint32_t expected) {
    for (uint32_t i = 0; i < IWL_POLL_LIMIT; ++i) {
        if ((IwlAx200ReadCsr(device, offset) & mask) == expected) return true;
        iwl_pause();
    }
    return false;
}

uint32_t IwlAx200ReadCsr(const IWL_AX200_DEVICE* device, uint32_t offset) {
    if (!device || !device->registers || (offset & 3U) != 0 ||
        offset > IWL_CSR_WINDOW_SIZE - sizeof(uint32_t)) return 0xFFFFFFFFU;
    uint32_t value = device->registers[offset / sizeof(uint32_t)];
    __asm__ volatile("" ::: "memory");
    return value;
}

static bool iwl_write_csr(IWL_AX200_DEVICE* device, uint32_t offset,
                          uint32_t value) {
    if (!device || !device->registers || (offset & 3U) != 0 ||
        offset > IWL_CSR_WINDOW_SIZE - sizeof(uint32_t)) return false;
    device->registers[offset / sizeof(uint32_t)] = value;
    __asm__ volatile("" ::: "memory");
    return true;
}

bool IwlAx200Attach(IWL_AX200_DEVICE* device, const PCI_DEVICE_INFO* pci) {
    if (!device || !pci || pci->vendor_id != IWL_AX200_VENDOR_ID ||
        pci->device_id != IWL_AX200_DEVICE_ID) return false;

    uint32_t bar0 = pci->bars[0];
    uint32_t bar_type = bar0 & IWL_PCI_BAR_MEMORY_TYPE_MASK;
    if ((bar0 & 1U) != 0 || bar_type == 0x2U || bar_type == 0x6U) {
        HalPrintf("[IWL] AX200 has an unsupported BAR0 encoding.\n");
        return false;
    }
    uint64_t bar_phys = (uint64_t)(bar0 & ~0xFU);
    if ((bar0 & IWL_PCI_BAR_MEMORY_TYPE_MASK) == IWL_PCI_BAR_64BIT) {
        if (pci->bars[1] == 0xFFFFFFFFU) return false;
        bar_phys |= (uint64_t)pci->bars[1] << 32;
    }
    if (bar_phys == 0 || bar_phys > UINT64_MAX - IWL_CSR_WINDOW_SIZE) return false;

    uint16_t command;
    if (!PciReadConfig16(pci, IWL_PCI_COMMAND, &command) ||
        !PciWriteConfig16(pci, IWL_PCI_COMMAND,
                          (uint16_t)(command | IWL_PCI_COMMAND_MEMORY))) {
        HalPrintf("[IWL] Could not enable AX200 PCI memory decoding.\n");
        return false;
    }

    volatile void* mapping = NULL;
    if (!MmMapDeviceMemory(bar_phys, IWL_CSR_WINDOW_SIZE, &mapping) || !mapping) {
        HalPrintf("[IWL] Could not map AX200 CSR BAR as uncached MMIO.\n");
        return false;
    }

    *device = (IWL_AX200_DEVICE){0};
    device->pci = pci;
    device->registers = (volatile uint32_t*)mapping;
    device->bar_physical = bar_phys;
    device->state = IWL_AX200_MAPPED;
    HalPrintf("[IWL] AX200 PCIe %02x:%02x.%u BAR0=%llx mapped; DMA remains disabled.\n",
              pci->bus, pci->device, pci->function,
              (unsigned long long)bar_phys);
    return true;
}

bool IwlAx200PowerUp(IWL_AX200_DEVICE* device) {
    if (!device || device->state != IWL_AX200_MAPPED || !device->registers)
        return false;

    uint32_t hw_if = IwlAx200ReadCsr(device, IWL_CSR_HW_IF_CONFIG_REG);
    uint32_t hw_rev = IwlAx200ReadCsr(device, IWL_CSR_HW_REV);
    if (hw_if == 0xFFFFFFFFU || hw_rev == 0xFFFFFFFFU) goto fail;
    device->hardware_revision = hw_rev;

    /* Request host ownership; AX200 uses the pre-BZ Gen2 CSR bit definitions. */
    if (!iwl_write_csr(device, IWL_CSR_HW_IF_CONFIG_REG,
                       hw_if | IWL_HW_IF_PCI_OWN_SET | IWL_HW_IF_HAP_WAKE))
        goto fail;
    if (!iwl_wait_mask(device, IWL_CSR_HW_IF_CONFIG_REG,
                       IWL_HW_IF_PCI_OWN_SET, IWL_HW_IF_PCI_OWN_SET)) {
        HalPrintf("[IWL] AX200 PCI ownership request timed out.\n");
        goto fail;
    }
    if (!iwl_write_csr(device, IWL_CSR_MBOX_SET_REG, IWL_MBOX_OS_ALIVE))
        goto fail;

    uint32_t gp = IwlAx200ReadCsr(device, IWL_CSR_GP_CNTRL);
    device->rfkill_asserted = (gp & IWL_GP_RF_KILL) == 0;
    if (device->rfkill_asserted) {
        HalPrintf("[IWL] AX200 hardware RF-kill is asserted.\n");
        goto fail;
    }

    /* Conservative PCIe/APM workarounds used by the Intel Gen2 transport. */
    (void)iwl_write_csr(device, IWL_CSR_GIO_REG,
                        IwlAx200ReadCsr(device, IWL_CSR_GIO_REG) |
                        IWL_GIO_L0S_DISABLED);
    (void)iwl_write_csr(device, IWL_CSR_GIO_CHICKEN_BITS,
                        IwlAx200ReadCsr(device, IWL_CSR_GIO_CHICKEN_BITS) |
                        IWL_GIO_L1A_NO_L0S_RX);
    (void)iwl_write_csr(device, IWL_CSR_DBG_HPET_MEM_REG,
                        IwlAx200ReadCsr(device, IWL_CSR_DBG_HPET_MEM_REG) |
                        IWL_DBG_HPET_MEM_VALUE);

    gp = IwlAx200ReadCsr(device, IWL_CSR_GP_CNTRL);
    if (!iwl_write_csr(device, IWL_CSR_GP_CNTRL, gp | IWL_GP_INIT_DONE))
        goto fail;
    if (!iwl_wait_mask(device, IWL_CSR_GP_CNTRL,
                       IWL_GP_MAC_CLOCK_READY | IWL_GP_GOING_TO_SLEEP,
                       IWL_GP_MAC_CLOCK_READY)) {
        /* Try the documented wake request once before giving up. */
        hw_if = IwlAx200ReadCsr(device, IWL_CSR_HW_IF_CONFIG_REG);
        (void)iwl_write_csr(device, IWL_CSR_HW_IF_CONFIG_REG,
                            hw_if | IWL_HW_IF_WAKE_ME);
        if (!iwl_wait_mask(device, IWL_CSR_GP_CNTRL,
                           IWL_GP_MAC_CLOCK_READY | IWL_GP_GOING_TO_SLEEP,
                           IWL_GP_MAC_CLOCK_READY)) {
            HalPrintf("[IWL] AX200 MAC clock did not become ready.\n");
            goto fail;
        }
    }

    gp = IwlAx200ReadCsr(device, IWL_CSR_GP_CNTRL);
    if (!iwl_write_csr(device, IWL_CSR_GP_CNTRL,
                       gp | IWL_GP_MAC_ACCESS_REQ)) goto fail;
    if (!iwl_wait_mask(device, IWL_CSR_GP_CNTRL,
                       IWL_GP_MAC_CLOCK_READY | IWL_GP_GOING_TO_SLEEP,
                       IWL_GP_MAC_CLOCK_READY)) {
        HalPrintf("[IWL] AX200 MAC register access request timed out.\n");
        goto fail;
    }

    device->mac_powered = true;
    device->state = IWL_AX200_POWERED;
    HalPrintf("[IWL] AX200 MAC access acquired (CSR clock ready); no firmware/device DMA started.\n");
    return true;

fail:
    device->state = IWL_AX200_FAILED;
    return false;
}

static bool iwl_stage_section_dma(const IWL_FW_SECTION* source,
                                  IWL_AX200_DMA_SECTION* target) {
    if (!source || !target) return false;
    if (source->length == 0 &&
        (source->device_address == IWL_FW_CPU1_CPU2_SEPARATOR ||
         source->device_address == IWL_FW_PAGING_SEPARATOR)) {
        *target = (IWL_AX200_DMA_SECTION){
            .device_address = source->device_address,
            .tlv_type = source->tlv_type
        };
        return true;
    }
    if (!source->data || source->length == 0 || source->length > UINT32_MAX)
        return false;
    size_t pages = (source->length + PAGE_SIZE - 1U) / PAGE_SIZE;
    if (pages == 0 || pages > UINT32_MAX) return false;
    uint64_t physical = MmAllocDmaPages(pages, IWL_DMA_ADDRESS_LIMIT);
    if (!physical) return false;
    memcpy((void*)(uintptr_t)(physical + MmGetHhdmOffset()),
           source->data, source->length);
    *target = (IWL_AX200_DMA_SECTION){
        .physical = physical,
        .page_count = (uint32_t)pages,
        .length = (uint32_t)source->length,
        .device_address = source->device_address,
        .tlv_type = source->tlv_type
    };
    return true;
}

bool IwlAx200BuildFirmwareDramMap(const IWL_AX200_DEVICE* device,
                                  bool runtime_image,
                                  IWL_AX200_FW_DRAM_MAP* map) {
    if (!device || !map || !device->firmware_dma_staged) return false;
    memset(map, 0, sizeof(*map));

    const IWL_AX200_DMA_SECTION* sections = runtime_image
        ? device->runtime_dma : device->init_dma;
    uint16_t section_count = runtime_image
        ? device->firmware.runtime_section_count
        : device->firmware.init_section_count;
    uint16_t lmac_count = 0, umac_count = 0, paging_count = 0;
    uint8_t phase = 0; /* 0: LMAC, 1: UMAC, 2: paging */

    if (section_count == 0 || section_count > IWL_FW_MAX_SECTIONS) return false;
    for (uint16_t i = 0; i < section_count; ++i) {
        const IWL_AX200_DMA_SECTION* section = &sections[i];
        if (section->device_address == IWL_FW_CPU1_CPU2_SEPARATOR) {
            if (phase != 0 || section->length != 0 || section->physical != 0)
                return false;
            phase = 1;
            continue;
        }
        if (section->device_address == IWL_FW_PAGING_SEPARATOR) {
            if (phase != 1 || section->length != 0 || section->physical != 0)
                return false;
            phase = 2;
            continue;
        }
        if (section->length == 0 || section->page_count == 0 ||
            section->physical == 0 ||
            (section->physical & (PAGE_SIZE - 1U)) != 0 ||
            section->physical >= IWL_DMA_ADDRESS_LIMIT ||
            (uint64_t)section->page_count * PAGE_SIZE >
                IWL_DMA_ADDRESS_LIMIT - section->physical ||
            section->length > (uint64_t)section->page_count * PAGE_SIZE)
            return false;
        if (phase == 0) {
            if (lmac_count >= IWL_FW_MAX_SECTIONS) return false;
            map->lmac_img[lmac_count++] = section->physical;
        } else if (phase == 1) {
            if (umac_count >= IWL_FW_MAX_SECTIONS) return false;
            map->umac_img[umac_count++] = section->physical;
        } else {
            if (paging_count >= IWL_FW_MAX_SECTIONS) return false;
            map->virtual_img[paging_count++] = section->physical;
        }
    }
    return lmac_count + umac_count + paging_count > 0;
}

static bool iwl_dma_region_valid(const IWL_AX200_DMA_REGION* region,
                                 uint32_t minimum_size) {
    if (!region || !region->physical || !region->page_count ||
        region->length < minimum_size ||
        (region->physical & (PAGE_SIZE - 1U)) != 0 ||
        region->physical >= IWL_DMA_ADDRESS_LIMIT) return false;
    uint64_t allocated = (uint64_t)region->page_count * PAGE_SIZE;
    return allocated <= IWL_DMA_ADDRESS_LIMIT - region->physical &&
           region->length <= allocated;
}

bool IwlAx200BuildContextInfo(const IWL_AX200_DEVICE* device,
                              bool runtime_image,
                              const IWL_AX200_DMA_REGION* rx_free,
                              const IWL_AX200_DMA_REGION* rx_used,
                              const IWL_AX200_DMA_REGION* rx_status,
                              const IWL_AX200_DMA_REGION* command_queue,
                              IWL_AX200_CONTEXT_INFO* context) {
    if (!device || !context || !device->firmware_dma_staged ||
        !device->hardware_revision ||
        !iwl_dma_region_valid(rx_free, IWL_AX200_RX_FREE_DESC_BYTES) ||
        !iwl_dma_region_valid(rx_used, IWL_AX200_RX_USED_DESC_BYTES) ||
        !iwl_dma_region_valid(rx_status, IWL_AX200_RX_STATUS_BYTES) ||
        !iwl_dma_region_valid(command_queue, IWL_AX200_CMD_TFD_BYTES))
        return false;

    IWL_AX200_FW_DRAM_MAP dram;
    if (!IwlAx200BuildFirmwareDramMap(device, runtime_image, &dram))
        return false;

    memset(context, 0, sizeof(*context));
    context->mac_id = (uint16_t)device->hardware_revision;
    context->version = 0;
    context->size_dwords = (uint16_t)(sizeof(*context) / sizeof(uint32_t));
    context->control_flags = IWL_CONTEXT_INFO_TFD_FORMAT_LONG |
        (IWL_CONTEXT_INFO_RX_QUEUE_LOG2 << 4) |
        (IWL_CONTEXT_INFO_RB_SIZE_4K << 9);
    context->rbd.free_rbd_addr = rx_free->physical;
    context->rbd.used_rbd_addr = rx_used->physical;
    context->rbd.status_wr_ptr = rx_status->physical;
    context->hcmd.cmd_queue_addr = command_queue->physical;
    /* Linux TFD_QUEUE_CB_SIZE(32): log2(entries) minus three. */
    context->hcmd.cmd_queue_size = IWL_CONTEXT_INFO_CMD_QUEUE_SIZE_CB;
    context->dram = dram;
    return true;
}

static bool iwl_allocate_dma_region(IWL_AX200_DMA_REGION* region,
                                    uint32_t length) {
    if (!region || length == 0) return false;
    size_t pages = ((size_t)length + PAGE_SIZE - 1U) / PAGE_SIZE;
    uint64_t physical = MmAllocDmaPages(pages, IWL_DMA_ADDRESS_LIMIT);
    if (!physical) return false;
    *region = (IWL_AX200_DMA_REGION){
        .physical = physical,
        .page_count = (uint32_t)pages,
        .length = length
    };
    return true;
}

void IwlAx200ReleaseContextDma(IWL_AX200_DEVICE* device) {
    if (!device) return;
    if (device->state == IWL_AX200_FIRMWARE_BOOTING ||
        device->state == IWL_AX200_FIRMWARE_ALIVE_IRQ ||
        device->state == IWL_AX200_FIRMWARE_ALIVE) {
        HalPrintf("[IWL] Refusing to free AX200 DMA memory while firmware may own it.\n");
        return;
    }
    IWL_AX200_DMA_REGION* regions[] = {
        &device->rx_free_ring, &device->rx_used_ring, &device->rx_status,
        &device->rx_buffers, &device->command_queue,
        &device->tx_queue_tfd, &device->tx_queue_byte_count,
        &device->context_info_dma
    };
    for (size_t i = 0; i < sizeof(regions) / sizeof(regions[0]); ++i) {
        if (regions[i]->physical && regions[i]->page_count)
            MmFreeContiguousPages(regions[i]->physical, regions[i]->page_count);
        memset(regions[i], 0, sizeof(*regions[i]));
    }
    device->context_dma_prepared = false;
    device->tx_queue_alloc_pending = false;
    device->tx_queue_allocated = false;
    device->tx_queue_alloc_failed = false;
    device->tx_queue_command_sequence = 0;
    device->tx_queue_id = 0;
    device->tx_queue_write_pointer = 0;
    if (device->state == IWL_AX200_CONTEXT_READY)
        device->state = IWL_AX200_FIRMWARE_STAGED;
}

bool IwlAx200PrepareContext(IWL_AX200_DEVICE* device, bool runtime_image) {
    if (!device || !device->mac_powered ||
        device->state != IWL_AX200_FIRMWARE_STAGED ||
        !device->firmware_dma_staged || device->context_dma_prepared)
        return false;

    if (!iwl_allocate_dma_region(&device->rx_free_ring,
                                 IWL_AX200_RX_FREE_DESC_BYTES) ||
        !iwl_allocate_dma_region(&device->rx_used_ring,
                                 IWL_AX200_RX_USED_DESC_BYTES) ||
        !iwl_allocate_dma_region(&device->rx_status,
                                 IWL_AX200_RX_STATUS_BYTES) ||
        !iwl_allocate_dma_region(&device->rx_buffers,
                                 IWL_AX200_RX_RING_ENTRIES * PAGE_SIZE) ||
        !iwl_allocate_dma_region(&device->command_queue,
                                 IWL_AX200_CMD_STORAGE_BYTES) ||
        !iwl_allocate_dma_region(&device->context_info_dma,
                                 sizeof(IWL_AX200_CONTEXT_INFO)))
        goto fail;

    uint64_t* free_ring = (uint64_t*)(uintptr_t)
        (device->rx_free_ring.physical + MmGetHhdmOffset());
    /* One slot must remain unused to distinguish a full ring from an empty
     * one. Linux's Gen2 queue restocker uses num_rbds - 1 for this reason. */
    for (uint32_t i = 0; i < IWL_AX200_RX_RING_ENTRIES - 1U; ++i) {
        uint64_t buffer_phys = device->rx_buffers.physical +
                               (uint64_t)i * PAGE_SIZE;
        free_ring[i] = buffer_phys | (uint64_t)(i + 1U);
    }

    IWL_AX200_CONTEXT_INFO* context = (IWL_AX200_CONTEXT_INFO*)(uintptr_t)
        (device->context_info_dma.physical + MmGetHhdmOffset());
    if (!IwlAx200BuildContextInfo(device, runtime_image,
                                  &device->rx_free_ring,
                                  &device->rx_used_ring,
                                  &device->rx_status,
                                  &device->command_queue, context))
        goto fail;

    __asm__ volatile("" ::: "memory");
    device->context_dma_prepared = true;
    device->runtime_context_prepared = runtime_image;
    device->firmware_alive_notification_valid = false;
    device->rx_read_index = 0;
    device->rx_write_index = IWL_AX200_RX_RING_ENTRIES - 1U;
    device->rx_write_index_actual = 0;
    device->firmware_alive_status = 0;
    device->init_complete_notification_valid = false;
    device->command_sequence_pending = 0;
    device->command_write_index = 0;
    device->command_pending = false;
    device->command_response_ready = false;
    memset(&device->command_response, 0, sizeof(device->command_response));
    device->command_deadline_tick = 0;
    device->nvm_state = IWL_AX200_NVM_IDLE;
    device->scan_state = IWL_AX200_SCAN_IDLE;
    device->scan_command_sequence = 0;
    device->scan_uid = 0;
    device->scan_complete_status = 0;
    device->scan_complete_notification_valid = false;
    device->scan_result_count = 0;
    memset(device->scan_results, 0, sizeof(device->scan_results));
    device->nvm_section = 0;
    device->nvm_offset = 0;
    device->nvm_command_sequence = 0;
    memset(device->nvm_section_lengths, 0, sizeof(device->nvm_section_lengths));
    memset(device->nvm_sections, 0, sizeof(device->nvm_sections));
    device->rx_notification_count = 0;
    device->rx_malformed_count = 0;
    device->rx_notification_dropped = 0;
    device->notification_head = 0;
    device->notification_tail = 0;
    device->notification_count = 0;
    device->state = IWL_AX200_CONTEXT_READY;
    HalPrintf("[IWL] AX200 Gen2 context-info, 256-entry RX rings, and 32-entry command TFD ring prepared; DMA engine remains stopped.\n");
    return true;

fail:
    IwlAx200ReleaseContextDma(device);
    HalPrintf("[IWL] AX200 context/ring DMA preparation failed; firmware was not started.\n");
    return false;
}

bool IwlAx200StartFirmware(IWL_AX200_DEVICE* device) {
    if (!device || device->state != IWL_AX200_CONTEXT_READY ||
        !device->context_dma_prepared || !device->mac_powered ||
        !device->context_info_dma.physical ||
        device->context_info_dma.physical >= IWL_DMA_ADDRESS_LIMIT)
        return false;

    uint32_t gp = IwlAx200ReadCsr(device, IWL_CSR_GP_CNTRL);
    if (gp == 0xFFFFFFFFU || (gp & IWL_GP_RF_KILL) == 0) {
        device->rfkill_asserted = true;
        HalPrintf("[IWL] AX200 firmware start refused: hardware RF-kill is active.\n");
        return false;
    }

    uint16_t command;
    if (!PciReadConfig16(device->pci, IWL_PCI_COMMAND, &command) ||
        !PciWriteConfig16(device->pci, IWL_PCI_COMMAND,
                          (uint16_t)(command | IWL_PCI_COMMAND_MEMORY | 0x0004U))) {
        HalPrintf("[IWL] AX200 PCI bus mastering could not be enabled.\n");
        return false;
    }

    /* The OS has no MSI/INTx dispatcher for AX200 yet. Keep host interrupts
     * masked and poll the latched CSR bits until RX event handling is added. */
    if (!iwl_write_csr(device, IWL_CSR_INT_MASK, 0) ||
        !iwl_write_csr(device, IWL_CSR_INT, 0xFFFFFFFFU) ||
        !iwl_write_csr(device, IWL_CSR_CTXT_INFO_BA,
                       (uint32_t)device->context_info_dma.physical) ||
        !iwl_write_csr(device, IWL_CSR_CTXT_INFO_BA + 4U,
                       (uint32_t)(device->context_info_dma.physical >> 32))) {
        HalPrintf("[IWL] AX200 context-info publication failed.\n");
        return false;
    }

    /* Publish the initial RX free-descriptor producer index. RFH consumes
     * indices in groups of eight; the ring deliberately leaves one slot free. */
    uint16_t initial_rx_widx = (uint16_t)(device->rx_write_index & ~7U);
    if (!iwl_write_csr(device, IWL_CSR_RFH_Q0_FRBDCB_WIDX_TRG,
                       initial_rx_widx)) {
        HalPrintf("[IWL] AX200 initial RX producer index could not be published.\n");
        return false;
    }
    device->rx_write_index_actual = initial_rx_widx;

    __asm__ volatile("" ::: "memory");
    uint32_t prph_address = (IWL_UREG_CPU_INIT_RUN & 0x000FFFFFU) | (3U << 24);
    if (!iwl_write_csr(device, IWL_CSR_HBUS_TARG_PRPH_WADDR, prph_address) ||
        !iwl_write_csr(device, IWL_CSR_HBUS_TARG_PRPH_WDAT, 1U)) {
        HalPrintf("[IWL] AX200 firmware CPU_INIT_RUN request failed.\n");
        return false;
    }

    (void)IwlAx200ReadCsr(device, IWL_CSR_GP_CNTRL); /* flush posted MMIO writes */
    device->state = IWL_AX200_FIRMWARE_BOOTING;
    device->firmware_boot_start_tick = HalGetTickCount();
    HalPrintf("[IWL] AX200 context published and Gen2 firmware loader started; polling will validate the RX firmware ALIVE status.\n");
    return true;
}

static void iwl_store_scan_bss(IWL_AX200_DEVICE* device,
                               const WIFI_BSS_INFO* bss, int8_t rssi) {
    for (uint8_t i = 0; i < device->scan_result_count; ++i) {
        IWL_AX200_BSS_RESULT* result = &device->scan_results[i];
        if (memcmp(result->bss.bssid, bss->bssid, sizeof(bss->bssid)) == 0) {
            result->bss = *bss;
            result->rssi_dbm = rssi;
            return;
        }
    }
    if (device->scan_result_count < IWL_AX200_SCAN_RESULT_LIMIT) {
        IWL_AX200_BSS_RESULT* result =
            &device->scan_results[device->scan_result_count++];
        result->bss = *bss;
        result->rssi_dbm = rssi;
        return;
    }

    uint8_t weakest = 0;
    for (uint8_t i = 1; i < device->scan_result_count; ++i)
        if (device->scan_results[i].rssi_dbm <
            device->scan_results[weakest].rssi_dbm) weakest = i;
    if (rssi > device->scan_results[weakest].rssi_dbm) {
        device->scan_results[weakest].bss = *bss;
        device->scan_results[weakest].rssi_dbm = rssi;
    }
}

static void iwl_record_scan_bss(IWL_AX200_DEVICE* device,
                                const volatile uint8_t* payload,
                                size_t payload_length) {
    if (!device || !payload) return;
    bool scan_active =
        device->scan_state == IWL_AX200_SCAN_REQUEST_WAIT ||
        device->scan_state == IWL_AX200_SCAN_ACTIVE;
    if (!scan_active && !device->rx_frame_callback) return;

    uint8_t frame[IWL_AX200_RX_FRAME_MAX_BYTES];
    size_t frame_length = 0;
    int8_t rssi = -127;
    if (!IwlUmacScanExtractRxMpduV1(payload, payload_length, frame,
                                    sizeof(frame), &frame_length, &rssi))
        return;

    if (scan_active) {
        WIFI_BSS_INFO bss;
        if (WifiParseBssFrame(frame, frame_length, &bss))
            iwl_store_scan_bss(device, &bss, rssi);
    }
    if (device->rx_frame_callback)
        device->rx_frame_callback(device->rx_frame_context, frame,
                                  frame_length, rssi);
}

static void iwl_process_scan_notification(IWL_AX200_DEVICE* device,
                                          uint8_t command, uint8_t group,
                                          const volatile uint8_t* payload,
                                          size_t payload_length) {
    if (!device) return;
    if (command == IWL_RX_MPDU_NOTIFICATION_ID && group == 0) {
        iwl_record_scan_bss(device, payload, payload_length);
        return;
    }
    if (command == IWL_SCAN_COMPLETE_NOTIFICATION_ID &&
        group == IWL_SCAN_GROUP && payload_length >= 16U) {
        uint32_t uid = iwl_read_le32(payload);
        if (uid != device->scan_uid) return;
        device->scan_complete_status = payload[6];
        device->scan_complete_notification_valid = true;
        if (device->scan_state == IWL_AX200_SCAN_ACTIVE) {
            device->scan_state = device->scan_complete_status ==
                                     IWL_SCAN_COMPLETE_STATUS_SUCCESS
                                     ? IWL_AX200_SCAN_COMPLETE
                                     : IWL_AX200_SCAN_FAILED;
        }
    }
}

static void iwl_queue_notification(IWL_AX200_DEVICE* device,
                                   uint8_t command, uint8_t group,
                                   uint16_t sequence,
                                   const volatile uint8_t* payload,
                                   size_t payload_length) {
    /* Host-command replies echo the 16-bit queue/index sequence. Retire the
     * single outstanding command even if the software notification queue is
     * full; otherwise a harmless UI backlog could strand the DMA slot. */
    if (device->command_pending && sequence == device->command_sequence_pending) {
        IWL_AX200_NOTIFICATION* response = &device->command_response;
        response->command = command;
        response->group = group;
        response->sequence = sequence;
        size_t response_length = payload_length;
        if (response_length > sizeof(response->payload))
            response_length = sizeof(response->payload);
        response->payload_length = (uint16_t)response_length;
        response->payload_truncated = response_length != payload_length;
        for (size_t i = 0; i < response_length; ++i)
            response->payload[i] = payload[i];
        device->command_response_ready = true;
        device->command_pending = false;
        device->command_deadline_tick = 0;
    }
    if (device->notification_count >= IWL_AX200_NOTIFICATION_QUEUE_DEPTH) {
        device->rx_notification_dropped++;
        return;
    }
    IWL_AX200_NOTIFICATION* event =
        &device->notifications[device->notification_tail];
    event->command = command;
    event->group = group;
    event->sequence = sequence;
    size_t copy_length = payload_length;
    if (copy_length > sizeof(event->payload)) copy_length = sizeof(event->payload);
    event->payload_length = (uint16_t)copy_length;
    event->payload_truncated = copy_length != payload_length;
    for (size_t i = 0; i < copy_length; ++i) event->payload[i] = payload[i];
    device->notification_tail = (uint8_t)((device->notification_tail + 1U) %
                                          IWL_AX200_NOTIFICATION_QUEUE_DEPTH);
    device->notification_count++;
}

bool IwlAx200PopNotification(IWL_AX200_DEVICE* device,
                              IWL_AX200_NOTIFICATION* notification) {
    if (!device || !notification || device->notification_count == 0) return false;
    *notification = device->notifications[device->notification_head];
    device->notification_head = (uint8_t)((device->notification_head + 1U) %
                                          IWL_AX200_NOTIFICATION_QUEUE_DEPTH);
    device->notification_count--;
    return true;
}

bool IwlAx200SubmitHostCommand(IWL_AX200_DEVICE* device,
                                uint8_t command_id, uint8_t group_id,
                                uint8_t version, const void* payload,
                                size_t payload_length, uint16_t* sequence) {
    if (sequence) *sequence = 0;
    if (!device || !sequence || device->state != IWL_AX200_FIRMWARE_ALIVE ||
        !device->firmware_alive_notification_valid || !device->context_dma_prepared ||
        device->command_pending || device->command_response_ready ||
        !device->command_queue.physical ||
        device->command_queue.length < IWL_AX200_CMD_STORAGE_BYTES ||
        device->command_write_index >= IWL_AX200_CMD_QUEUE_ENTRIES)
        return false;

    uint8_t index = device->command_write_index;
    uint64_t buffer_physical = device->command_queue.physical +
        IWL_AX200_CMD_TFD_BYTES + (uint64_t)index * IWL_HCMD_BUFFER_BYTES;
    uint64_t descriptor_offset = (uint64_t)index * IWL_HCMD_TFD_BYTES;
    if (buffer_physical >= IWL_DMA_ADDRESS_LIMIT ||
        descriptor_offset + IWL_HCMD_TFD_BYTES > device->command_queue.length ||
        (uint64_t)IWL_AX200_CMD_TFD_BYTES +
            (uint64_t)(index + 1U) * IWL_HCMD_BUFFER_BYTES >
            device->command_queue.length)
        return false;

    IWL_AX200_HOST_CMD_RING* ring = (IWL_AX200_HOST_CMD_RING*)(uintptr_t)(
        device->command_queue.physical + MmGetHhdmOffset());
    uint8_t* tfd = (uint8_t*)&ring->descriptors[index];
    uint8_t* command_buffer = ring->command_buffers[index];
    size_t command_length = 0;
    uint16_t command_sequence = 0;
    if (!IwlHcmdBuild(tfd, command_buffer, buffer_physical, 0, index,
                      command_id, group_id, version, payload, payload_length,
                      &command_length, &command_sequence))
        return false;
    UNUSED(command_length);

    /* Make both the TFD and command bytes visible before handing the index to
     * the device. The first implementation is deliberately serialized: one
     * outstanding command keeps DMA ownership bounded until an exact reply. */
    __asm__ volatile("sfence" ::: "memory");
    device->command_sequence_pending = command_sequence;
    device->command_pending = true;
    device->command_deadline_tick = HalGetTickCount() +
                                    IWL_HOST_COMMAND_TIMEOUT_MS;
    uint8_t next = (uint8_t)((index + 1U) % IWL_AX200_CMD_QUEUE_ENTRIES);
    if (!iwl_write_csr(device, IWL_CSR_HBUS_TARG_WRPTR, next)) {
        device->command_pending = false;
        device->command_deadline_tick = 0;
        return false;
    }
    (void)IwlAx200ReadCsr(device, IWL_CSR_GP_CNTRL);
    device->command_write_index = next;
    *sequence = command_sequence;
    return true;
}

bool IwlAx200TakeHostCommandResponse(IWL_AX200_DEVICE* device,
                                      uint16_t sequence,
                                      IWL_AX200_NOTIFICATION* response) {
    if (!device || !response || !device->command_response_ready ||
        device->command_response.sequence != sequence)
        return false;
    *response = device->command_response;
    memset(&device->command_response, 0, sizeof(device->command_response));
    device->command_response_ready = false;
    return true;
}

static void iwl_release_tx_queue_dma(IWL_AX200_DEVICE* device) {
    IWL_AX200_DMA_REGION* regions[] = {
        &device->tx_queue_tfd, &device->tx_queue_byte_count
    };
    for (size_t i = 0; i < sizeof(regions) / sizeof(regions[0]); ++i) {
        if (regions[i]->physical && regions[i]->page_count)
            MmFreeContiguousPages(regions[i]->physical, regions[i]->page_count);
        memset(regions[i], 0, sizeof(*regions[i]));
    }
}

bool IwlAx200StartManagementTxQueue(IWL_AX200_DEVICE* device,
                                     uint32_t station_mask, uint8_t tid,
                                     uint8_t command_version,
                                     uint16_t* sequence) {
    if (sequence) *sequence = 0;
    if (!device || !sequence ||
        device->state != IWL_AX200_FIRMWARE_ALIVE ||
        !device->firmware_alive_notification_valid ||
        (command_version != 3U && command_version != 4U) ||
        device->tx_queue_alloc_pending || device->tx_queue_allocated ||
        device->tx_queue_alloc_failed ||
        device->tx_queue_tfd.physical ||
        device->tx_queue_byte_count.physical)
        return false;

    const uint32_t tfd_bytes =
        IWL_AX200_TX_QUEUE_ENTRIES * IWL_GEN2_TFD_SLOT_BYTES;
    const uint32_t bc_bytes = IWL_AX200_TX_QUEUE_ENTRIES * sizeof(uint16_t);
    if (!iwl_allocate_dma_region(&device->tx_queue_tfd, tfd_bytes) ||
        !iwl_allocate_dma_region(&device->tx_queue_byte_count, bc_bytes)) {
        iwl_release_tx_queue_dma(device);
        return false;
    }

    memset((void*)(uintptr_t)(device->tx_queue_tfd.physical + MmGetHhdmOffset()),
           0, tfd_bytes);
    memset((void*)(uintptr_t)(device->tx_queue_byte_count.physical +
                              MmGetHhdmOffset()), 0, bc_bytes);

    uint8_t payload[IWL_TXQ_CONFIG_ADD_BYTES];
    if (!IwlTxqBuildAddCommandV3(payload, sizeof(payload), station_mask, tid,
                                 IWL_AX200_TX_QUEUE_ENTRIES, 0,
                                 device->tx_queue_byte_count.physical,
                                 device->tx_queue_tfd.physical)) {
        iwl_release_tx_queue_dma(device);
        return false;
    }

    uint16_t command_sequence = 0;
    if (!IwlAx200SubmitHostCommand(device, IWL_TXQ_CONFIG_COMMAND_ID,
                                   IWL_TXQ_CONFIG_GROUP_ID, command_version,
                                   payload, sizeof(payload),
                                   &command_sequence)) {
        iwl_release_tx_queue_dma(device);
        return false;
    }
    device->tx_queue_command_sequence = command_sequence;
    device->tx_queue_alloc_pending = true;
    *sequence = command_sequence;
    return true;
}

bool IwlAx200CompleteManagementTxQueue(IWL_AX200_DEVICE* device,
                                        uint16_t sequence) {
    if (!device || !device->tx_queue_alloc_pending ||
        sequence != device->tx_queue_command_sequence)
        return false;

    IWL_AX200_NOTIFICATION response;
    if (!IwlAx200TakeHostCommandResponse(device, sequence, &response))
        return false;
    device->tx_queue_alloc_pending = false;

    /* The firmware owns both DMA regions after the ADD was submitted. Keep
     * them pinned even on a malformed/error response; freeing them here could
     * leave firmware DMA pointed into recycled memory. */
    if (response.command != IWL_TXQ_CONFIG_COMMAND_ID ||
        response.group != IWL_TXQ_CONFIG_GROUP_ID ||
        response.payload_truncated || response.payload_length != 8U) {
        device->tx_queue_alloc_failed = true;
        return false;
    }
    uint16_t queue_id = iwl_read_le16(response.payload);
    uint16_t flags = iwl_read_le16(response.payload + 2U);
    uint16_t write_pointer = iwl_read_le16(response.payload + 4U);
    uint16_t reserved = iwl_read_le16(response.payload + 6U);
    if (flags != 0 || reserved != 0 ||
        queue_id >= IWL_AX200_TX_QUEUE_ID_LIMIT) {
        device->tx_queue_alloc_failed = true;
        return false;
    }
    device->tx_queue_id = queue_id;
    device->tx_queue_write_pointer =
        (uint16_t)(write_pointer & (IWL_AX200_TX_QUEUE_ENTRIES - 1U));
    device->tx_queue_allocated = true;
    return true;
}

static uint16_t iwl_read_le16(const volatile uint8_t* bytes) {
    return (uint16_t)bytes[0] | (uint16_t)((uint16_t)bytes[1] << 8);
}

static uint32_t iwl_read_le32(const volatile uint8_t* bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static uint16_t iwl_nvm_read_le16(const uint8_t* bytes) {
    return (uint16_t)bytes[0] | (uint16_t)((uint16_t)bytes[1] << 8);
}

static void iwl_nvm_write_le16(uint8_t* bytes, uint16_t value) {
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
}

static void iwl_nvm_fail(IWL_AX200_DEVICE* device, const char* reason) {
    device->nvm_state = IWL_AX200_NVM_FAILED;
    device->command_response_ready = false;
    HalPrintf("[IWL] AX200 NVM initialization failed: %s.\n", reason);
}

void IwlAx200ServiceNvmInit(IWL_AX200_DEVICE* device) {
    if (!device || device->state != IWL_AX200_FIRMWARE_ALIVE ||
        !device->firmware_alive_notification_valid ||
        device->nvm_state == IWL_AX200_NVM_READY ||
        device->nvm_state == IWL_AX200_NVM_FAILED)
        return;

    if (device->nvm_state == IWL_AX200_NVM_IDLE) {
        device->nvm_section = 0;
        device->nvm_offset = 0;
        device->nvm_state = IWL_AX200_NVM_INIT_CFG_SEND;
    }

    /* Unified INIT firmware must be told which host-command phases will
     * follow ALIVE before issuing NVM_ACCESS. Match Linux's INIT_NVM flag. */
    if (device->nvm_state == IWL_AX200_NVM_INIT_CFG_SEND) {
        uint8_t payload[4] = {0};
        payload[0] = (uint8_t)IWL_INIT_EXTENDED_CFG_NVM_FLAG;
        if (!IwlAx200SubmitHostCommand(device,
                                       IWL_INIT_EXTENDED_CFG_CMD_ID,
                                       IWL_INIT_EXTENDED_CFG_GROUP, 1,
                                       payload, sizeof(payload),
                                       &device->nvm_command_sequence)) {
            iwl_nvm_fail(device, "INIT_EXTENDED_CFG_CMD could not be queued");
            return;
        }
        device->nvm_state = IWL_AX200_NVM_INIT_CFG_WAIT;
        return;
    }

    if (device->nvm_state == IWL_AX200_NVM_INIT_CFG_WAIT) {
        IWL_AX200_NOTIFICATION response;
        if (!IwlAx200TakeHostCommandResponse(device,
                                              device->nvm_command_sequence,
                                              &response)) return;
        if (response.command != IWL_INIT_EXTENDED_CFG_CMD_ID ||
            response.group != IWL_INIT_EXTENDED_CFG_GROUP ||
            response.payload_truncated) {
            iwl_nvm_fail(device, "INIT_EXTENDED_CFG_CMD response mismatch");
            return;
        }
        device->nvm_state = IWL_AX200_NVM_READ_SEND;
    }

    if (device->nvm_state == IWL_AX200_NVM_READ_SEND) {
        if (device->nvm_section >= IWL_AX200_NVM_SECTION_COUNT) {
            if (device->nvm_section_lengths[1] == 0 ||
                device->nvm_section_lengths[3] == 0) {
                iwl_nvm_fail(device, "required software/regulatory NVM section missing");
                return;
            }
            device->nvm_state = IWL_AX200_NVM_COMPLETE_SEND;
        } else {
            uint8_t payload[8] = {0};
            payload[0] = 0; /* NVM_READ_OPCODE */
            payload[1] = 0; /* NVM_ACCESS_TARGET_CACHE */
            iwl_nvm_write_le16(payload + 2, device->nvm_section);
            iwl_nvm_write_le16(payload + 4, device->nvm_offset);
            iwl_nvm_write_le16(payload + 6, IWL_NVM_READ_CHUNK);
            if (!IwlAx200SubmitHostCommand(device, IWL_NVM_ACCESS_CMD_ID,
                                           IWL_NVM_ACCESS_GROUP, 2,
                                           payload, sizeof(payload),
                                           &device->nvm_command_sequence)) {
                iwl_nvm_fail(device, "NVM_ACCESS_CMD could not be queued");
                return;
            }
            device->nvm_state = IWL_AX200_NVM_READ_WAIT;
            return;
        }
    }

    if (device->nvm_state == IWL_AX200_NVM_READ_WAIT) {
        IWL_AX200_NOTIFICATION response;
        if (!IwlAx200TakeHostCommandResponse(device,
                                              device->nvm_command_sequence,
                                              &response)) return;
        if (response.command != IWL_NVM_ACCESS_CMD_ID ||
            response.group != IWL_NVM_ACCESS_GROUP ||
            response.payload_truncated || response.payload_length < 8U) {
            iwl_nvm_fail(device, "malformed NVM_ACCESS response");
            return;
        }
        uint16_t offset = iwl_nvm_read_le16(response.payload);
        uint16_t length = iwl_nvm_read_le16(response.payload + 2);
        uint16_t section = iwl_nvm_read_le16(response.payload + 4);
        uint16_t status = iwl_nvm_read_le16(response.payload + 6);
        if (section != device->nvm_section) {
            iwl_nvm_fail(device, "NVM response section mismatch");
            return;
        }
        if (status == IWL_NVM_READ_INVALID_ADDRESS) {
            device->nvm_section++;
            device->nvm_offset = 0;
            device->nvm_state = IWL_AX200_NVM_READ_SEND;
            return;
        }
        if (status != IWL_NVM_READ_SUCCESS || offset != device->nvm_offset ||
            length > IWL_NVM_READ_CHUNK ||
            (size_t)length + 8U > response.payload_length ||
            (size_t)offset + length > IWL_AX200_NVM_SECTION_MAX) {
            iwl_nvm_fail(device, "NVM response bounds or status invalid");
            return;
        }
        if (length) {
            memcpy(device->nvm_sections[section] + offset,
                   response.payload + 8U, length);
            device->nvm_section_lengths[section] = (uint16_t)(offset + length);
        }
        if (length == IWL_NVM_READ_CHUNK) {
            if ((size_t)device->nvm_offset + length >=
                IWL_AX200_NVM_SECTION_MAX) {
                iwl_nvm_fail(device, "NVM section exceeds bounded storage");
                return;
            }
            device->nvm_offset = (uint16_t)(device->nvm_offset + length);
            device->nvm_state = IWL_AX200_NVM_READ_SEND;
        } else {
            device->nvm_section++;
            device->nvm_offset = 0;
            device->nvm_state = IWL_AX200_NVM_READ_SEND;
        }
        return;
    }

    if (device->nvm_state == IWL_AX200_NVM_COMPLETE_SEND) {
        /* API v1 carries a reserved little-endian u32, initialized to zero. */
        const uint8_t payload[4] = {0};
        if (!IwlAx200SubmitHostCommand(device, IWL_NVM_ACCESS_COMPLETE_ID,
                                       IWL_NVM_ACCESS_GROUP, 1,
                                       payload, sizeof(payload),
                                       &device->nvm_command_sequence)) {
            iwl_nvm_fail(device, "NVM_ACCESS_COMPLETE could not be queued");
            return;
        }
        device->nvm_state = IWL_AX200_NVM_COMPLETE_WAIT;
        return;
    }

    if (device->nvm_state == IWL_AX200_NVM_COMPLETE_WAIT) {
        IWL_AX200_NOTIFICATION response;
        if (!IwlAx200TakeHostCommandResponse(device,
                                              device->nvm_command_sequence,
                                              &response)) return;
        if (response.command != IWL_NVM_ACCESS_COMPLETE_ID ||
            response.group != IWL_NVM_ACCESS_GROUP) {
            iwl_nvm_fail(device, "NVM_ACCESS_COMPLETE response mismatch");
            return;
        }
        device->nvm_state = IWL_AX200_NVM_PHY_CFG_SEND;
    }

    if (device->nvm_state == IWL_AX200_NVM_PHY_CFG_SEND) {
        if (!device->runtime_context_prepared ||
            !device->firmware.phy_sku_present ||
            !device->firmware.runtime_calib_present ||
            !device->firmware.phy_cmd_version_present) {
            iwl_nvm_fail(device, "unified runtime firmware lacks PHY SKU, regular calibration, or PHY command-version metadata");
            return;
        }
        uint8_t payload[28] = {0};
        uint32_t phy_config = device->firmware.phy_config;
        payload[0] = (uint8_t)phy_config;
        payload[1] = (uint8_t)(phy_config >> 8);
        payload[2] = (uint8_t)(phy_config >> 16);
        payload[3] = (uint8_t)(phy_config >> 24);
        uint32_t flow = device->firmware.runtime_calib_flow_trigger;
        uint32_t event = device->firmware.runtime_calib_event_trigger;
        payload[4] = (uint8_t)flow;
        payload[5] = (uint8_t)(flow >> 8);
        payload[6] = (uint8_t)(flow >> 16);
        payload[7] = (uint8_t)(flow >> 24);
        payload[8] = (uint8_t)event;
        payload[9] = (uint8_t)(event >> 8);
        payload[10] = (uint8_t)(event >> 16);
        payload[11] = (uint8_t)(event >> 24);
        size_t payload_length = device->firmware.phy_cmd_version >= 3U
                                    ? sizeof(payload) : 12U;
        device->init_complete_notification_valid = false;
        if (!IwlAx200SubmitHostCommand(device,
                                       IWL_PHY_CONFIGURATION_CMD_ID,
                                       IWL_PHY_CONFIGURATION_GROUP,
                                       device->firmware.phy_cmd_version,
                                       payload, payload_length,
                                       &device->nvm_command_sequence)) {
            iwl_nvm_fail(device, "PHY_CONFIGURATION_CMD could not be queued");
            return;
        }
        device->nvm_state = IWL_AX200_NVM_PHY_CFG_WAIT;
        return;
    }

    if (device->nvm_state == IWL_AX200_NVM_PHY_CFG_WAIT) {
        IWL_AX200_NOTIFICATION response;
        if (!IwlAx200TakeHostCommandResponse(device,
                                              device->nvm_command_sequence,
                                              &response)) return;
        if (response.command != IWL_PHY_CONFIGURATION_CMD_ID ||
            response.group != IWL_PHY_CONFIGURATION_GROUP ||
            response.payload_truncated) {
            iwl_nvm_fail(device, "PHY_CONFIGURATION_CMD response mismatch");
            return;
        }
        device->nvm_state = IWL_AX200_NVM_INIT_COMPLETE_WAIT;
    }

    if (device->nvm_state == IWL_AX200_NVM_INIT_COMPLETE_WAIT &&
        device->init_complete_notification_valid) {
        device->nvm_state = IWL_AX200_NVM_READY;
        HalPrintf("[IWL] AX200 unified runtime firmware initialization complete: NVM software=%u regulatory=%u hardware=%u bytes; PHY config acknowledged.\n",
                  device->nvm_section_lengths[1],
                  device->nvm_section_lengths[3],
                  device->nvm_section_lengths[10]);
    }
}

bool IwlAx200GetNvmSection(const IWL_AX200_DEVICE* device, uint8_t section,
                           const uint8_t** data, size_t* length) {
    if (!device || !data || !length || section >= IWL_AX200_NVM_SECTION_COUNT ||
        device->nvm_state != IWL_AX200_NVM_READY ||
        device->nvm_section_lengths[section] == 0) return false;
    *data = device->nvm_sections[section];
    *length = device->nvm_section_lengths[section];
    return true;
}

void IwlAx200SetRxFrameCallback(IWL_AX200_DEVICE* device,
                                IWL_AX200_RX_FRAME_CALLBACK callback,
                                void* context) {
    if (!device) return;
    device->rx_frame_callback = callback;
    device->rx_frame_context = context;
}

bool IwlAx200StartPassiveScan(IWL_AX200_DEVICE* device) {
    if (!device || device->state != IWL_AX200_FIRMWARE_ALIVE ||
        !device->runtime_context_prepared ||
        device->nvm_state != IWL_AX200_NVM_READY ||
        device->command_pending || device->command_response_ready ||
        (device->scan_state != IWL_AX200_SCAN_IDLE &&
         device->scan_state != IWL_AX200_SCAN_COMPLETE &&
         device->scan_state != IWL_AX200_SCAN_FAILED) ||
        !device->firmware.scan_cfg_cmd_version_present ||
        device->firmware.scan_cfg_cmd_version != 5U ||
        !device->firmware.scan_req_cmd_version_present ||
        device->firmware.scan_req_cmd_version != 12U)
        return false;

    uint32_t phy = device->firmware.phy_config;
    uint32_t tx_antennas = (phy >> 16) & 0xFU;
    uint32_t rx_antennas = (phy >> 20) & 0xFU;
    uint8_t payload[IWL_UMAC_SCAN_CONFIG_V5_BYTES];
    size_t payload_length = 0;
    if (!IwlUmacScanBuildConfigV5(payload, sizeof(payload), tx_antennas,
                                  rx_antennas, &payload_length))
        return false;

    device->scan_result_count = 0;
    memset(device->scan_results, 0, sizeof(device->scan_results));
    device->scan_uid = IWL_UMAC_SCAN_UID_PASSIVE_DISCOVERY;
    device->scan_complete_status = 0;
    device->scan_complete_notification_valid = false;
    if (!IwlAx200SubmitHostCommand(device, IWL_SCAN_CFG_CMD_ID,
                                   IWL_SCAN_GROUP,
                                   device->firmware.scan_cfg_cmd_version,
                                   payload, payload_length,
                                   &device->scan_command_sequence)) {
        device->scan_state = IWL_AX200_SCAN_FAILED;
        return false;
    }
    device->scan_state = IWL_AX200_SCAN_CONFIG_WAIT;
    return true;
}

void IwlAx200ServiceScan(IWL_AX200_DEVICE* device) {
    if (!device || device->state != IWL_AX200_FIRMWARE_ALIVE) return;

    if (device->scan_state == IWL_AX200_SCAN_CONFIG_WAIT) {
        IWL_AX200_NOTIFICATION response;
        if (!IwlAx200TakeHostCommandResponse(device,
                                              device->scan_command_sequence,
                                              &response)) return;
        if (response.command != IWL_SCAN_CFG_CMD_ID ||
            response.group != IWL_SCAN_GROUP ||
            response.payload_truncated) {
            device->scan_state = IWL_AX200_SCAN_FAILED;
            return;
        }
        uint8_t payload[IWL_HCMD_MAX_PAYLOAD];
        size_t payload_length = 0;
        if (!IwlUmacScanBuildPassiveRequestV12(
                payload, sizeof(payload), device->scan_uid, &payload_length) ||
            !IwlAx200SubmitHostCommand(device, IWL_SCAN_REQ_UMAC_CMD_ID,
                                       IWL_SCAN_GROUP, 12,
                                       payload, payload_length,
                                       &device->scan_command_sequence)) {
            device->scan_state = IWL_AX200_SCAN_FAILED;
            return;
        }
        device->scan_state = IWL_AX200_SCAN_REQUEST_WAIT;
        return;
    }

    if (device->scan_state == IWL_AX200_SCAN_REQUEST_WAIT) {
        IWL_AX200_NOTIFICATION response;
        if (!IwlAx200TakeHostCommandResponse(device,
                                              device->scan_command_sequence,
                                              &response)) return;
        if (response.command != IWL_SCAN_REQ_UMAC_CMD_ID ||
            response.group != IWL_SCAN_GROUP ||
            response.payload_truncated) {
            device->scan_state = IWL_AX200_SCAN_FAILED;
            return;
        }
        device->scan_state = device->scan_complete_notification_valid
            ? (device->scan_complete_status == IWL_SCAN_COMPLETE_STATUS_SUCCESS
                   ? IWL_AX200_SCAN_COMPLETE : IWL_AX200_SCAN_FAILED)
            : IWL_AX200_SCAN_ACTIVE;
    }
}

IWL_AX200_SCAN_STATE IwlAx200GetScanState(const IWL_AX200_DEVICE* device) {
    return device ? device->scan_state : IWL_AX200_SCAN_FAILED;
}

size_t IwlAx200GetScanResultCount(const IWL_AX200_DEVICE* device) {
    return device ? device->scan_result_count : 0;
}

bool IwlAx200GetScanResult(const IWL_AX200_DEVICE* device, size_t index,
                           IWL_AX200_BSS_RESULT* result) {
    if (!device || !result || index >= device->scan_result_count) return false;
    *result = device->scan_results[index];
    return true;
}

/* Return a completed RX buffer to the RFH free list. The software read index
 * and producer index retain one empty slot, matching the Gen2 ring semantics. */
static bool iwl_recycle_rx_buffer(IWL_AX200_DEVICE* device, uint16_t virtual_id) {
    const uint16_t mask = IWL_AX200_RX_RING_ENTRIES - 1U;
    uint16_t free_slots = (uint16_t)(device->rx_read_index -
                                     device->rx_write_index - 1U) & mask;
    if (!free_slots || virtual_id == 0 ||
        virtual_id > IWL_AX200_RX_RING_ENTRIES) return false;

    volatile uint64_t* free_ring = (volatile uint64_t*)(uintptr_t)
        (device->rx_free_ring.physical + MmGetHhdmOffset());
    uint64_t buffer_physical = device->rx_buffers.physical +
                               (uint64_t)(virtual_id - 1U) * PAGE_SIZE;
    free_ring[device->rx_write_index] = buffer_physical | virtual_id;
    __asm__ volatile("sfence" ::: "memory");

    device->rx_write_index = (uint16_t)((device->rx_write_index + 1U) & mask);
    uint16_t write_actual = (uint16_t)(device->rx_write_index & ~7U);
    if (write_actual != device->rx_write_index_actual) {
        if (!iwl_write_csr(device, IWL_CSR_RFH_Q0_FRBDCB_WIDX_TRG,
                           write_actual)) return false;
        device->rx_write_index_actual = write_actual;
    }
    return true;
}

/* Process bounded Gen2 completion descriptors and return their RX buffers to
 * the device; 802.11 data RX and full firmware initialization remain absent. */
static bool iwl_process_rx_alive(IWL_AX200_DEVICE* device) {
    if (!device->context_dma_prepared ||
        device->rx_status.length < IWL_AX200_RX_STATUS_BYTES ||
        device->rx_used_ring.length < IWL_AX200_RX_USED_DESC_BYTES ||
        device->rx_buffers.length < IWL_AX200_RX_RING_ENTRIES * PAGE_SIZE)
        return false;

    uint64_t hhdm = MmGetHhdmOffset();
    volatile uint8_t* status = (volatile uint8_t*)(uintptr_t)
        (device->rx_status.physical + hhdm);
    uint16_t closed = iwl_read_le16(status) & 0x0FFFU;
    closed &= (IWL_AX200_RX_RING_ENTRIES - 1U);
    __asm__ volatile("lfence" ::: "memory");

    volatile uint8_t* used = (volatile uint8_t*)(uintptr_t)
        (device->rx_used_ring.physical + hhdm);
    volatile uint8_t* buffers = (volatile uint8_t*)(uintptr_t)
        (device->rx_buffers.physical + hhdm);
    const uint32_t buffer_size = device->rx_buffers.length /
                                 IWL_AX200_RX_RING_ENTRIES;
    if (buffer_size < PAGE_SIZE) return false;

    uint32_t budget = IWL_AX200_RX_RING_ENTRIES;
    while (device->rx_read_index != closed && budget--) {
        uint16_t ring_index = device->rx_read_index;
        uint32_t completion = iwl_read_le32(
            used + (size_t)ring_index * sizeof(uint32_t));
        uint16_t virtual_id = (uint16_t)(completion & IWL_RX_CPL_VID_MASK);
        if (virtual_id == 0 || virtual_id > IWL_AX200_RX_RING_ENTRIES) {
            device->rx_malformed_count++;
            device->state = IWL_AX200_FAILED;
            HalPrintf("[IWL] AX200 RX completion has invalid buffer ID %u.\n",
                      virtual_id);
            return false;
        }

        __asm__ volatile("lfence" ::: "memory");
        volatile uint8_t* rb = buffers + (size_t)(virtual_id - 1U) * buffer_size;
        size_t offset = 0;
        while (offset + 4U + 4U <= buffer_size) {
            uint32_t length_flags = iwl_read_le32(rb + offset);
            if (length_flags == IWL_RX_FRAME_INVALID) break;
            uint32_t frame_length = length_flags & IWL_RX_FRAME_SIZE_MASK;
            if (frame_length < 4U || frame_length > buffer_size - offset - 4U) {
                device->rx_malformed_count++;
                break;
            }

            uint8_t command = rb[offset + 4U];
            uint8_t group = rb[offset + 5U];
            uint16_t sequence = iwl_read_le16(rb + offset + 6U);
            size_t payload_length = frame_length - 4U;
            iwl_queue_notification(device, command, group, sequence,
                                  rb + offset + 8U, payload_length);
            iwl_process_scan_notification(device, command, group,
                                          rb + offset + 8U, payload_length);
            if (group == 0 && command == IWL_INIT_COMPLETE_NOTIFICATION_ID) {
                device->init_complete_notification_valid = true;
            }
            if (group == 0 && command == IWL_CMD_UCODE_ALIVE_NTFY) {
                if (payload_length < 4U) {
                    device->rx_malformed_count++;
                    device->state = IWL_AX200_FAILED;
                    HalPrintf("[IWL] AX200 firmware ALIVE notification is truncated.\n");
                    return false;
                }
                uint16_t alive_status = iwl_read_le16(rb + offset + 8U);
                uint16_t alive_flags = iwl_read_le16(rb + offset + 10U);
                device->firmware_alive_status = alive_status;
                if (alive_status != IWL_ALIVE_STATUS_OK) {
                    device->rfkill_asserted =
                        (alive_flags & IWL_ALIVE_FLAG_RFKILL) != 0;
                    device->state = IWL_AX200_FAILED;
                    HalPrintf("[IWL] AX200 firmware ALIVE reported failure (status=0x%04x, flags=0x%04x).\n",
                              alive_status, alive_flags);
                    return false;
                }
                device->firmware_alive_notification_valid = true;
                device->state = IWL_AX200_FIRMWARE_ALIVE;
                HalPrintf("[IWL] AX200 firmware ALIVE notification decoded (status=0x%04x); minimal serialized host-command TX is available but not hardware-validated.\n",
                          alive_status);
            }

            device->rx_notification_count++;
            size_t consumed = (size_t)frame_length + sizeof(uint32_t);
            size_t aligned = (consumed + IWL_RX_FRAME_ALIGN - 1U) &
                             ~(size_t)(IWL_RX_FRAME_ALIGN - 1U);
            if (aligned > buffer_size - offset) break;
            offset += aligned;
        }
        device->rx_read_index = (uint16_t)((ring_index + 1U) &
                                           (IWL_AX200_RX_RING_ENTRIES - 1U));
        if (!iwl_recycle_rx_buffer(device, virtual_id)) {
            device->state = IWL_AX200_FAILED;
            HalPrintf("[IWL] AX200 RX buffer could not be recycled safely.\n");
            return false;
        }
    }
    return true;
}

bool IwlAx200PollFirmware(IWL_AX200_DEVICE* device) {
    if (!device || (device->state != IWL_AX200_FIRMWARE_BOOTING &&
                    device->state != IWL_AX200_FIRMWARE_ALIVE_IRQ &&
                    device->state != IWL_AX200_FIRMWARE_ALIVE)) return false;
    uint32_t causes = IwlAx200ReadCsr(device, IWL_CSR_INT);
    if (causes == 0xFFFFFFFFU) {
        device->state = IWL_AX200_FAILED;
        return false;
    }
    if (causes & IWL_INT_RF_KILL) {
        device->rfkill_asserted = true;
        (void)iwl_write_csr(device, IWL_CSR_INT, IWL_INT_RF_KILL);
        device->state = IWL_AX200_FAILED;
        HalPrintf("[IWL] AX200 RF-kill asserted during firmware boot.\n");
        return false;
    }
    if (causes & (IWL_INT_HW_ERROR | IWL_INT_SW_ERROR)) {
        (void)iwl_write_csr(device, IWL_CSR_INT,
                            causes & (IWL_INT_HW_ERROR | IWL_INT_SW_ERROR));
        device->state = IWL_AX200_FAILED;
        HalPrintf("[IWL] AX200 reported a hardware/software error during firmware boot.\n");
        return false;
    }
    if (causes & IWL_INT_ALIVE) {
        (void)iwl_write_csr(device, IWL_CSR_INT, IWL_INT_ALIVE);
        if (device->state == IWL_AX200_FIRMWARE_BOOTING)
            device->state = IWL_AX200_FIRMWARE_ALIVE_IRQ;
    }

    if (!iwl_process_rx_alive(device)) {
        if (device->state != IWL_AX200_FAILED)
            device->state = IWL_AX200_FAILED;
        return false;
    }
    if (device->command_pending &&
        HalGetTickCount() >= device->command_deadline_tick) {
        device->command_pending = false;
        device->command_deadline_tick = 0;
        device->state = IWL_AX200_FAILED;
        HalPrintf("[IWL] AX200 host command sequence 0x%04x timed out; refusing to reuse its DMA slot.\n",
                  device->command_sequence_pending);
        return false;
    }
    if (!device->firmware_alive_notification_valid) {
        uint64_t now = HalGetTickCount();
        if (now >= device->firmware_boot_start_tick &&
            now - device->firmware_boot_start_tick >=
                IWL_FIRMWARE_ALIVE_TIMEOUT_MS) {
            device->state = IWL_AX200_FAILED;
            HalPrintf("[IWL] AX200 firmware ALIVE notification timed out after %llu ms.\n",
                      (unsigned long long)IWL_FIRMWARE_ALIVE_TIMEOUT_MS);
            return false;
        }
    }
    return device->state == IWL_AX200_FIRMWARE_ALIVE_IRQ ||
           device->state == IWL_AX200_FIRMWARE_ALIVE;
}

void IwlAx200ReleaseFirmwareDma(IWL_AX200_DEVICE* device) {
    if (!device) return;
    if (device->state == IWL_AX200_FIRMWARE_BOOTING ||
        device->state == IWL_AX200_FIRMWARE_ALIVE_IRQ ||
        device->state == IWL_AX200_FIRMWARE_ALIVE) {
        HalPrintf("[IWL] Refusing to free AX200 firmware sections while device DMA may be active.\n");
        return;
    }
    if (device->context_dma_prepared) IwlAx200ReleaseContextDma(device);
    for (uint16_t i = 0; i < IWL_FW_MAX_SECTIONS; ++i) {
        IWL_AX200_DMA_SECTION* runtime = &device->runtime_dma[i];
        IWL_AX200_DMA_SECTION* init = &device->init_dma[i];
        if (runtime->physical && runtime->page_count)
            MmFreeContiguousPages(runtime->physical, runtime->page_count);
        if (init->physical && init->page_count)
            MmFreeContiguousPages(init->physical, init->page_count);
    }
    memset(device->runtime_dma, 0, sizeof(device->runtime_dma));
    memset(device->init_dma, 0, sizeof(device->init_dma));
    device->firmware_dma_staged = false;
    if (device->state == IWL_AX200_FIRMWARE_STAGED)
        device->state = device->mac_powered ? IWL_AX200_POWERED : IWL_AX200_MAPPED;
}

bool IwlAx200StageFirmware(IWL_AX200_DEVICE* device,
                           const uint8_t* firmware, size_t firmware_size) {
    if (!device || (device->state != IWL_AX200_MAPPED &&
                    device->state != IWL_AX200_POWERED) ||
        device->firmware_dma_staged) return false;
    IWL_FW_INFO parsed = {0};
    if (!IwlFirmwareParseAx200(firmware, firmware_size, &parsed)) {
        HalPrintf("[IWL] AX200 firmware container rejected (expected API 77 + init/runtime sections).\n");
        return false;
    }

    for (uint16_t i = 0; i < parsed.runtime_section_count; ++i) {
        if (!iwl_stage_section_dma(&parsed.runtime_sections[i],
                                  &device->runtime_dma[i])) goto dma_fail;
    }
    for (uint16_t i = 0; i < parsed.init_section_count; ++i) {
        if (!iwl_stage_section_dma(&parsed.init_sections[i],
                                  &device->init_dma[i])) goto dma_fail;
    }

    device->firmware = parsed;
    device->firmware_dma_staged = true;
    device->state = IWL_AX200_FIRMWARE_STAGED;
    HalPrintf("[IWL] AX200 API-77 firmware staged in low-address DMA buffers: %u runtime, %u init section(s); device upload/boot not started.\n",
              parsed.runtime_section_count, parsed.init_section_count);
    return true;

dma_fail:
    IwlAx200ReleaseFirmwareDma(device);
    HalPrintf("[IWL] AX200 DMA-safe firmware staging failed; no device transfer attempted.\n");
    return false;
}

IWL_AX200_STATE IwlAx200GetState(const IWL_AX200_DEVICE* device) {
    return device ? device->state : IWL_AX200_DETACHED;
}
