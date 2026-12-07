#include "../src/include/iwl_ax200.h"
#include "../src/include/mm.h"
#include "../src/include/pci.h"
#include <stdio.h>
#include <string.h>

#define FAKE_DMA_PHYS_BASE 0x00100000ULL
#define FAKE_DMA_BUFFER_SIZE (2U * 1024U * 1024U)
static uint8_t fake_dma_buffer[FAKE_DMA_BUFFER_SIZE] __attribute__((aligned(4096)));
static size_t fake_dma_next;
static volatile uint32_t fake_csr[2048];
static uint16_t fake_pci_command;
static uint64_t fake_tick;
static PCI_DEVICE_INFO fake_pci = {
    .vendor_id = IWL_AX200_VENDOR_ID,
    .device_id = IWL_AX200_DEVICE_ID
};

void HalPrintf(const char* format, ...) { (void)format; }
uint64_t HalGetTickCount(void) { return fake_tick; }
bool MmMapDeviceMemory(uint64_t phys, size_t length, volatile void** mapped) {
    (void)phys; (void)length; (void)mapped; return false;
}
uint64_t MmAllocDmaPages(size_t count, uint64_t limit) {
    size_t bytes = count * PAGE_SIZE;
    uint64_t physical = FAKE_DMA_PHYS_BASE + fake_dma_next;
    if (!count || bytes > FAKE_DMA_BUFFER_SIZE - fake_dma_next ||
        physical + bytes > limit) return 0;
    fake_dma_next += bytes;
    memset(fake_dma_buffer + (size_t)(physical - FAKE_DMA_PHYS_BASE), 0, bytes);
    return physical;
}
uint64_t MmGetHhdmOffset(void) {
    return (uint64_t)(uintptr_t)fake_dma_buffer - FAKE_DMA_PHYS_BASE;
}
void MmFreeContiguousPages(uint64_t phys, size_t count) {
    (void)phys; (void)count;
}
bool PciReadConfig16(const PCI_DEVICE_INFO* device, uint8_t offset, uint16_t* value) {
    if (!device || offset != 4 || !value) return false;
    *value = fake_pci_command;
    return true;
}
bool PciWriteConfig16(const PCI_DEVICE_INFO* device, uint8_t offset, uint16_t value) {
    if (!device || offset != 4) return false;
    fake_pci_command = value;
    return true;
}
bool IwlFirmwareParseAx200(const uint8_t* data, size_t size, IWL_FW_INFO* info) {
    (void)data; (void)size; (void)info; return false;
}

int main(void) {
    IWL_AX200_DEVICE device = {0};
    IWL_AX200_FW_DRAM_MAP map;
    device.firmware_dma_staged = true;
    device.firmware.runtime_section_count = 5;
    device.runtime_dma[0] = (IWL_AX200_DMA_SECTION){
        .physical = 0x00100000, .page_count = 2, .length = 4097,
        .device_address = 0x10000, .tlv_type = 19
    };
    device.runtime_dma[1].device_address = IWL_FW_CPU1_CPU2_SEPARATOR;
    device.runtime_dma[2] = (IWL_AX200_DMA_SECTION){
        .physical = 0x00200000, .page_count = 1, .length = 256,
        .device_address = 0x20000, .tlv_type = 19
    };
    device.runtime_dma[3].device_address = IWL_FW_PAGING_SEPARATOR;
    device.runtime_dma[4] = (IWL_AX200_DMA_SECTION){
        .physical = 0x00300000, .page_count = 1, .length = 1024,
        .device_address = 0x30000, .tlv_type = 19
    };

    if (!IwlAx200BuildFirmwareDramMap(&device, true, &map) ||
        map.lmac_img[0] != 0x00100000 || map.umac_img[0] != 0x00200000 ||
        map.virtual_img[0] != 0x00300000 || map.lmac_img[1] != 0 ||
        map.umac_img[1] != 0 || map.virtual_img[1] != 0) {
        fprintf(stderr, "AX200 runtime sections were not mapped in Gen2 context order\n");
        return 1;
    }

    device.firmware.init_section_count = 3;
    device.init_dma[0] = (IWL_AX200_DMA_SECTION){
        .physical = 0x00400000, .page_count = 1, .length = 64,
        .device_address = 0x40000, .tlv_type = 20
    };
    device.init_dma[1].device_address = IWL_FW_CPU1_CPU2_SEPARATOR;
    device.init_dma[2] = (IWL_AX200_DMA_SECTION){
        .physical = 0x00500000, .page_count = 1, .length = 64,
        .device_address = 0x50000, .tlv_type = 20
    };
    if (!IwlAx200BuildFirmwareDramMap(&device, false, &map) ||
        map.lmac_img[0] != 0x00400000 || map.umac_img[0] != 0x00500000 ||
        map.virtual_img[0] != 0) {
        fprintf(stderr, "AX200 init sections were not mapped in Gen2 context order\n");
        return 1;
    }

    device.hardware_revision = 0x12345678U;
    IWL_AX200_DMA_REGION rx_free = { 0x00600000, 1, 2048 };
    IWL_AX200_DMA_REGION rx_used = { 0x00601000, 1, 1024 };
    IWL_AX200_DMA_REGION rx_status = { 0x00602000, 1, 12 };
    IWL_AX200_DMA_REGION cmd_queue = { 0x00603000, 16, 65536 };
    IWL_AX200_CONTEXT_INFO context;
    if (!IwlAx200BuildContextInfo(&device, false, &rx_free, &rx_used,
                                  &rx_status, &cmd_queue, &context) ||
        context.mac_id != 0x5678U || context.version != 0 ||
        context.size_dwords != 448U || context.control_flags != 0x0980U ||
        context.rbd.free_rbd_addr != rx_free.physical ||
        context.rbd.used_rbd_addr != rx_used.physical ||
        context.rbd.status_wr_ptr != rx_status.physical ||
        context.hcmd.cmd_queue_addr != cmd_queue.physical ||
        context.hcmd.cmd_queue_size != 2 ||
        context.dram.lmac_img[0] != 0x00400000 ||
        context.dram.umac_img[0] != 0x00500000) {
        fprintf(stderr, "AX200 Gen2 context-info v1 fields/layout mismatch\n");
        return 1;
    }
    IWL_AX200_DMA_REGION invalid_cmd_queue = {
        0xFFFFF000ULL, 2, 65536
    };
    if (IwlAx200BuildContextInfo(&device, false, &rx_free, &rx_used,
                                 &rx_status, &invalid_cmd_queue, &context)) {
        fprintf(stderr, "AX200 context accepted a DMA region crossing 4 GiB\n");
        return 1;
    }

    device.state = IWL_AX200_FIRMWARE_STAGED;
    device.mac_powered = true;
    fake_dma_next = 0;
    if (!IwlAx200PrepareContext(&device, false) ||
        device.state != IWL_AX200_CONTEXT_READY ||
        !device.context_dma_prepared ||
        device.rx_buffers.length != IWL_AX200_RX_RING_ENTRIES * PAGE_SIZE ||
        device.command_queue.length != sizeof(IWL_AX200_HOST_CMD_RING)) {
        fprintf(stderr, "AX200 failed to assemble Gen2 boot DMA memory\n");
        return 1;
    }
    const uint64_t* free_ring = (const uint64_t*)(uintptr_t)
        (device.rx_free_ring.physical + MmGetHhdmOffset());
    const uint64_t expected_first = device.rx_buffers.physical | 1U;
    const uint64_t expected_last = device.rx_buffers.physical +
        (IWL_AX200_RX_RING_ENTRIES - 2U) * PAGE_SIZE |
        (IWL_AX200_RX_RING_ENTRIES - 1U);
    const IWL_AX200_CONTEXT_INFO* prepared = (const IWL_AX200_CONTEXT_INFO*)(uintptr_t)
        (device.context_info_dma.physical + MmGetHhdmOffset());
    if (free_ring[0] != expected_first ||
        free_ring[IWL_AX200_RX_RING_ENTRIES - 2U] != expected_last ||
        free_ring[IWL_AX200_RX_RING_ENTRIES - 1U] != 0 ||
        device.rx_write_index != IWL_AX200_RX_RING_ENTRIES - 1U ||
        prepared->rbd.free_rbd_addr != device.rx_free_ring.physical ||
        prepared->hcmd.cmd_queue_addr != device.command_queue.physical ||
        prepared->dram.umac_img[0] != 0x00500000) {
        fprintf(stderr, "AX200 prepared RX ring/context contents mismatch\n");
        return 1;
    }
    IwlAx200ReleaseContextDma(&device);
    if (device.state != IWL_AX200_FIRMWARE_STAGED || device.context_dma_prepared) {
        fprintf(stderr, "AX200 context DMA cleanup did not restore staged state\n");
        return 1;
    }

    device.pci = &fake_pci;
    device.registers = fake_csr;
    device.state = IWL_AX200_FIRMWARE_STAGED;
    fake_dma_next = 0;
    fake_pci_command = 0x0002U;
    memset((void*)fake_csr, 0, sizeof(fake_csr));
    fake_csr[0x024U / 4U] = 0x08000000U; /* RF-kill released */
    if (!IwlAx200PrepareContext(&device, false) ||
        !IwlAx200StartFirmware(&device) ||
        device.state != IWL_AX200_FIRMWARE_BOOTING ||
        (fake_pci_command & 0x0006U) != 0x0006U ||
        fake_csr[0x040U / 4U] != (uint32_t)device.context_info_dma.physical ||
        fake_csr[0x044U / 4U] != 0 ||
        fake_csr[0x444U / 4U] != (0x00A05C44U & 0x000FFFFFU) + (3U << 24) ||
        fake_csr[0x44CU / 4U] != 1U ||
        fake_csr[0x1C80U / 4U] != ((IWL_AX200_RX_RING_ENTRIES - 1U) & ~7U)) {
        fprintf(stderr, "AX200 context publication/CPU_INIT_RUN sequence mismatch\n");
        return 1;
    }
    fake_csr[0x008U / 4U] = 1U; /* CSR_INT_BIT_ALIVE */
    if (!IwlAx200PollFirmware(&device) ||
        device.state != IWL_AX200_FIRMWARE_ALIVE_IRQ) {
        fprintf(stderr, "AX200 firmware ALIVE interrupt was not polled\n");
        return 1;
    }

    /* Model one Gen2 RX completion carrying UCODE_ALIVE_NTFY status=0xCAFE. */
    fake_csr[0x008U / 4U] = 0;
    uint8_t* rx_used_bytes = (uint8_t*)(uintptr_t)
        (device.rx_used_ring.physical + MmGetHhdmOffset());
    uint8_t* rx_status_bytes = (uint8_t*)(uintptr_t)
        (device.rx_status.physical + MmGetHhdmOffset());
    uint8_t* rx_buffer = (uint8_t*)(uintptr_t)
        (device.rx_buffers.physical + MmGetHhdmOffset());
    rx_used_bytes[0] = 1; /* completion virtual buffer ID */
    rx_status_bytes[0] = 1; /* closed_rb_num: one completion */
    rx_buffer[0] = 8; /* frame length: 4-byte header + 4-byte ALIVE status */
    rx_buffer[4] = 1; /* UCODE_ALIVE_NTFY */
    rx_buffer[5] = 0; /* legacy group */
    rx_buffer[6] = 0;
    rx_buffer[7] = 0x80; /* firmware-originated notification */
    rx_buffer[8] = 0xFE; /* ALIVE_STATUS_OK, little endian */
    rx_buffer[9] = 0xCA;
    rx_buffer[64] = 0;
    rx_buffer[65] = 0;
    rx_buffer[66] = 0x55;
    rx_buffer[67] = 0x55; /* frame end marker, little endian 0x55550000 */
    if (!IwlAx200PollFirmware(&device) ||
        device.state != IWL_AX200_FIRMWARE_ALIVE ||
        !device.firmware_alive_notification_valid ||
        device.firmware_alive_status != 0xCAFEU ||
        device.rx_read_index != 1 ||
        device.rx_write_index != 0 || free_ring[IWL_AX200_RX_RING_ENTRIES - 1U] != expected_first ||
        fake_csr[0x1C80U / 4U] != 0 || device.rx_notification_count != 1 ||
        device.rx_malformed_count != 0 || device.notification_count != 1) {
        fprintf(stderr, "AX200 firmware ALIVE RX notification was not validated\n");
        return 1;
    }
    IWL_AX200_NOTIFICATION event;
    if (!IwlAx200PopNotification(&device, &event) ||
        event.command != 1 || event.group != 0 || event.sequence != 0x8000U ||
        event.payload_length != 4 || event.payload[0] != 0xFE ||
        event.payload[1] != 0xCA || event.payload_truncated) {
        fprintf(stderr, "AX200 RX notification queue did not preserve ALIVE data\n");
        return 1;
    }

    /* Exercise the bounded host-command TX path against fake DMA/MMIO. */
    const uint8_t hcmd_payload[] = {0x51, 0xA2};
    uint16_t hcmd_sequence = UINT16_MAX;
    if (!IwlAx200SubmitHostCommand(&device, 0x2A, 0x03, 1,
                                  hcmd_payload, sizeof(hcmd_payload),
                                  &hcmd_sequence) ||
        hcmd_sequence != 0 || !device.command_pending ||
        device.command_sequence_pending != hcmd_sequence ||
        fake_csr[0x060U / 4U] != 1U ||
        IwlAx200SubmitHostCommand(&device, 0x2A, 0x03, 1,
                                  hcmd_payload, sizeof(hcmd_payload),
                                  &hcmd_sequence)) {
        fprintf(stderr, "AX200 command TX did not serialize and ring queue 0\n");
        return 1;
    }
    uint8_t* command_tfd = (uint8_t*)(uintptr_t)
        (device.command_queue.physical + MmGetHhdmOffset());
    uint8_t* command_bytes = command_tfd + 32U * 256U;
    if (command_tfd[0] != 1 || command_tfd[2] != 10 ||
        command_bytes[0] != 0x2A || command_bytes[1] != 0x03 ||
        command_bytes[2] != 0 || command_bytes[3] != 0 ||
        command_bytes[4] != sizeof(hcmd_payload) ||
        command_bytes[7] != 1 || command_bytes[8] != 0x51 ||
        command_bytes[9] != 0xA2) {
        fprintf(stderr, "AX200 command DMA slot contents were incorrect\n");
        return 1;
    }

    /* A matching firmware response releases the one outstanding slot. */
    uint8_t* rx_buffer_2 = rx_buffer + PAGE_SIZE;
    rx_used_bytes[4] = 2;
    rx_status_bytes[0] = 2;
    rx_buffer_2[0] = 7; /* 4-byte packet header + 3-byte payload */
    rx_buffer_2[4] = 0x22;
    rx_buffer_2[5] = 0x0C;
    rx_buffer_2[6] = (uint8_t)hcmd_sequence;
    rx_buffer_2[7] = (uint8_t)(hcmd_sequence >> 8);
    rx_buffer_2[8] = 0xAA;
    rx_buffer_2[9] = 0xBB;
    rx_buffer_2[10] = 0xCC;
    rx_buffer_2[64] = 0;
    rx_buffer_2[65] = 0;
    rx_buffer_2[66] = 0x55;
    rx_buffer_2[67] = 0x55;
    if (!IwlAx200PollFirmware(&device) || device.rx_read_index != 2 ||
        device.rx_write_index != 1 ||
        free_ring[0] != (device.rx_buffers.physical + PAGE_SIZE | 2U) ||
        device.command_pending || !device.command_response_ready ||
        !IwlAx200PopNotification(&device, &event) ||
        event.command != 0x22 || event.group != 0x0C ||
        event.sequence != hcmd_sequence || event.payload_length != 3 ||
        event.payload[0] != 0xAA || event.payload[1] != 0xBB ||
        event.payload[2] != 0xCC || event.payload_truncated) {
        fprintf(stderr, "AX200 RX notification was not copied for command handling\n");
        return 1;
    }
    IWL_AX200_NOTIFICATION command_response;
    if (!IwlAx200TakeHostCommandResponse(&device, hcmd_sequence,
                                          &command_response) ||
        command_response.command != 0x22 || command_response.group != 0x0C ||
        command_response.payload_length != 3 ||
        command_response.payload[0] != 0xAA ||
        command_response.payload[1] != 0xBB ||
        command_response.payload[2] != 0xCC ||
        device.command_response_ready) {
        fprintf(stderr, "AX200 matching host-command response was not retained safely\n");
        return 1;
    }
    IwlAx200ReleaseContextDma(&device);
    if (!device.context_dma_prepared ||
        device.state != IWL_AX200_FIRMWARE_ALIVE) {
        fprintf(stderr, "AX200 active firmware DMA memory was incorrectly freed\n");
        return 1;
    }

    device.state = IWL_AX200_FIRMWARE_BOOTING;
    device.firmware_alive_notification_valid = false;
    device.firmware_boot_start_tick = 0;
    fake_tick = 15000;
    if (IwlAx200PollFirmware(&device) || device.state != IWL_AX200_FAILED) {
        fprintf(stderr, "AX200 firmware ALIVE timeout was not bounded\n");
        return 1;
    }
    fake_tick = 0;

    device.runtime_dma[1].device_address = IWL_FW_PAGING_SEPARATOR;
    if (IwlAx200BuildFirmwareDramMap(&device, true, &map)) {
        fprintf(stderr, "AX200 accepted invalid separator ordering\n");
        return 1;
    }
    device.runtime_dma[1].device_address = IWL_FW_CPU1_CPU2_SEPARATOR;
    device.runtime_dma[4].physical = 0x100000000ULL;
    if (IwlAx200BuildFirmwareDramMap(&device, true, &map)) {
        fprintf(stderr, "AX200 accepted DMA section above the 32-bit limit\n");
        return 1;
    }

    puts("AX200 Linux Gen2 context-info and boot DMA layout vectors passed");
    return 0;
}
