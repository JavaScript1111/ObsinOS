#include "../include/iwl_ax200.h"
#include "../include/mm.h"
#include "../include/hal.h"
#include "../include/rtl.h"

#define IWL_CSR_WINDOW_SIZE 0x2000U
#define IWL_CSR_RFH_Q0_FRBDCB_WIDX_TRG 0x1C80U
#define IWL_CSR_HBUS_TARG_WRPTR 0x0460U
#define IWL_AX200_COMMAND_QUEUE_ID 0U
#define IWL_CSR_HW_IF_CONFIG_REG 0x000U
#define IWL_CSR_GP_CNTRL 0x024U
#define IWL_CSR_HW_REV 0x028U
#define IWL_CSR_GIO_REG 0x03CU
#define IWL_CSR_MBOX_SET_REG 0x088U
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
#define IWL_AX200_CMD_QUEUE_LOG2 5U
#define IWL_CONTEXT_INFO_CMD_QUEUE_SIZE_CB (IWL_AX200_CMD_QUEUE_LOG2 - 3U)
#define IWL_AX200_RX_FREE_DESC_BYTES (IWL_AX200_RX_RING_ENTRIES * 8U)
#define IWL_AX200_RX_USED_DESC_BYTES (IWL_AX200_RX_RING_ENTRIES * 4U)
#define IWL_AX200_RX_STATUS_BYTES 12U
#define IWL_AX200_CMD_TFD_BYTES (IWL_AX200_CMD_QUEUE_ENTRIES * 256U)
#define IWL_RX_FRAME_INVALID 0x55550000U
#define IWL_RX_FRAME_SIZE_MASK 0x00003FFFU
#define IWL_RX_FRAME_ALIGN 0x40U
#define IWL_RX_CPL_VID_MASK 0x00000FFFU
#define IWL_CMD_UCODE_ALIVE_NTFY 0x01U
#define IWL_ALIVE_STATUS_ERR 0xDEADU
#define IWL_ALIVE_STATUS_OK 0xCAFEU
#define IWL_ALIVE_FLAG_RFKILL 0x0001U
#define IWL_AX200_TFD_BUFFER_COUNT 25U
#define IWL_AX200_COMMAND_DATA_BYTES \
    (IWL_AX200_CMD_QUEUE_ENTRIES * PAGE_SIZE)

typedef struct __attribute__((packed)) {
    uint16_t length;
    uint64_t address;
} IWL_AX200_TFD_BUFFER;

typedef struct __attribute__((packed)) {
    uint16_t buffer_count;
    IWL_AX200_TFD_BUFFER buffers[IWL_AX200_TFD_BUFFER_COUNT];
    uint32_t reserved;
} IWL_AX200_TFD;

_Static_assert(sizeof(IWL_AX200_TFD) == 256U,
               "AX200 Gen2 host-command TFD layout mismatch");
_Static_assert(sizeof(IWL_AX200_CONTEXT_INFO) == 1792U,
               "Linux Gen2 context-info layout mismatch");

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
        &device->rx_buffers, &device->command_queue, &device->command_data,
        &device->context_info_dma
    };
    for (size_t i = 0; i < sizeof(regions) / sizeof(regions[0]); ++i) {
        if (regions[i]->physical && regions[i]->page_count)
            MmFreeContiguousPages(regions[i]->physical, regions[i]->page_count);
        memset(regions[i], 0, sizeof(*regions[i]));
    }
    device->context_dma_prepared = false;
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
                                 IWL_AX200_CMD_TFD_BYTES) ||
        !iwl_allocate_dma_region(&device->command_data,
                                 IWL_AX200_COMMAND_DATA_BYTES) ||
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
    device->rx_notification_count = 0;
    device->rx_malformed_count = 0;
    device->rx_notification_dropped = 0;
    device->notification_head = 0;
    device->notification_tail = 0;
    device->notification_count = 0;
    device->command_write_index = 0;
    device->command_inflight_count = 0;
    memset(device->command_inflight, 0, sizeof(device->command_inflight));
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

static void iwl_queue_notification(IWL_AX200_DEVICE* device,
                                   uint8_t command, uint8_t group,
                                   uint16_t sequence,
                                   const volatile uint8_t* payload,
                                   size_t payload_length) {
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

bool IwlAx200SendCommand(IWL_AX200_DEVICE* device, uint8_t command,
                         uint8_t group, const void* payload,
                         size_t payload_length, uint16_t* sequence) {
    if (!device || !sequence || (!payload && payload_length != 0) ||
        device->state != IWL_AX200_FIRMWARE_ALIVE ||
        !device->firmware_alive_notification_valid ||
        !device->context_dma_prepared || payload_length > IWL_AX200_CMD_PAYLOAD_MAX ||
        device->command_queue.length < IWL_AX200_CMD_TFD_BYTES ||
        device->command_data.length < IWL_AX200_COMMAND_DATA_BYTES ||
        device->command_inflight_count >= IWL_AX200_CMD_QUEUE_ENTRIES - 1U)
        return false;

    uint8_t slot = device->command_write_index;
    if (slot >= IWL_AX200_CMD_QUEUE_ENTRIES || device->command_inflight[slot])
        return false;

    uint64_t hhdm = MmGetHhdmOffset();
    IWL_AX200_TFD* descriptors = (IWL_AX200_TFD*)(uintptr_t)
        (device->command_queue.physical + hhdm);
    uint8_t* command_buffer = (uint8_t*)(uintptr_t)
        (device->command_data.physical + hhdm + (uint64_t)slot * PAGE_SIZE);
    uint16_t command_sequence =
        (uint16_t)(((uint16_t)IWL_AX200_COMMAND_QUEUE_ID << 8) | slot);
    size_t command_length = sizeof(uint32_t) + payload_length;
    memset(&descriptors[slot], 0, sizeof(descriptors[slot]));
    descriptors[slot].buffer_count = 1;
    descriptors[slot].buffers[0].length = (uint16_t)command_length;
    descriptors[slot].buffers[0].address = device->command_data.physical +
                                           (uint64_t)slot * PAGE_SIZE;
    command_buffer[0] = command;
    command_buffer[1] = group;
    command_buffer[2] = (uint8_t)command_sequence;
    command_buffer[3] = (uint8_t)(command_sequence >> 8);
    if (payload_length) memcpy(command_buffer + sizeof(uint32_t), payload,
                               payload_length);

    __asm__ volatile("sfence" ::: "memory");
    device->command_inflight[slot] = true;
    device->command_inflight_count++;
    uint8_t next = (uint8_t)((slot + 1U) &
                             (IWL_AX200_CMD_QUEUE_ENTRIES - 1U));
    if (!iwl_write_csr(device, IWL_CSR_HBUS_TARG_WRPTR,
                       ((uint32_t)IWL_AX200_COMMAND_QUEUE_ID << 16) | next)) {
        device->command_inflight[slot] = false;
        device->command_inflight_count--;
        return false;
    }
    (void)IwlAx200ReadCsr(device, IWL_CSR_HBUS_TARG_WRPTR);
    device->command_write_index = next;
    *sequence = command_sequence;
    return true;
}

static void iwl_complete_command_response(IWL_AX200_DEVICE* device,
                                          uint16_t sequence) {
    if (sequence & 0x8000U) return; /* unsolicited firmware notification */
    uint8_t queue = (uint8_t)((sequence >> 8) & 0x1FU);
    uint8_t slot = (uint8_t)(sequence & 0xFFU);
    if (queue != IWL_AX200_COMMAND_QUEUE_ID ||
        slot >= IWL_AX200_CMD_QUEUE_ENTRIES || !device->command_inflight[slot])
        return;
    device->command_inflight[slot] = false;
    if (device->command_inflight_count) device->command_inflight_count--;
}

static uint16_t iwl_read_le16(const volatile uint8_t* bytes) {
    return (uint16_t)bytes[0] | (uint16_t)((uint16_t)bytes[1] << 8);
}

static uint32_t iwl_read_le32(const volatile uint8_t* bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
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
 * the device. This still does not implement command or 802.11 data transport. */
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
            iwl_complete_command_response(device, sequence);
            iwl_queue_notification(device, command, group, sequence,
                                  rb + offset + 8U, payload_length);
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
                HalPrintf("[IWL] AX200 firmware ALIVE notification decoded (status=0x%04x); bounded host-command submission is available, but initialization commands and 802.11 data transport are not.\n",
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
