#include "../include/drivers.h"
#include "../include/pci.h"
#include "../include/mm.h"
#include "../include/hal.h"
#include "../include/rtl.h"

/* Intel 82540EM (the QEMU -device e1000 model). Polling-only first-stage driver. */
#define E1000_VENDOR_ID 0x8086
#define E1000_DEVICE_ID 0x100E
#define E1000_REG_CTRL  0x0000
#define E1000_REG_STATUS 0x0008
#define E1000_REG_EERD  0x0014
#define E1000_REG_IMC   0x00D8
#define E1000_REG_RCTL  0x0100
#define E1000_REG_TCTL  0x0400
#define E1000_REG_TIPG  0x0410
#define E1000_REG_RDBAL 0x2800
#define E1000_REG_RDBAH 0x2804
#define E1000_REG_RDLEN 0x2808
#define E1000_REG_RDH   0x2810
#define E1000_REG_RDT   0x2818
#define E1000_REG_TDBAL 0x3800
#define E1000_REG_TDBAH 0x3804
#define E1000_REG_TDLEN 0x3808
#define E1000_REG_TDH   0x3810
#define E1000_REG_TDT   0x3818
#define E1000_REG_RAL0  0x5400
#define E1000_REG_RAH0  0x5404

#define E1000_RING_COUNT 16
#define E1000_BUFFER_SIZE 2048
#define E1000_RX_PAGES 8
#define E1000_TX_PAGES 8

_Static_assert(E1000_RX_PAGES * PAGE_SIZE >= E1000_RING_COUNT * E1000_BUFFER_SIZE,
               "e1000 RX buffer allocation must cover every descriptor");
_Static_assert(E1000_TX_PAGES * PAGE_SIZE >= E1000_RING_COUNT * E1000_BUFFER_SIZE,
               "e1000 TX buffer allocation must cover every descriptor");
#define E1000_RXD_DD 0x01
#define E1000_TXD_DD 0x01
#define E1000_TXD_EOP 0x01
#define E1000_TXD_IFCS 0x02
#define E1000_TXD_RS 0x08

/* Hardware descriptor layouts from the 8254x datasheet. */
typedef struct __attribute__((packed)) {
    uint64_t address;
    uint16_t length;
    uint16_t checksum;
    uint8_t status;
    uint8_t errors;
    uint16_t special;
} E1000_RX_DESC;

typedef struct __attribute__((packed)) {
    uint64_t address;
    uint16_t length;
    uint8_t cso;
    uint8_t command;
    uint8_t status;
    uint8_t css;
    uint16_t special;
} E1000_TX_DESC;

static volatile uint32_t* g_regs;
static volatile E1000_RX_DESC* g_rx_ring;
static volatile E1000_TX_DESC* g_tx_ring;
static uint8_t* g_rx_buffers;
static uint8_t* g_tx_buffers;
static uint8_t g_mac[6];
static uint16_t g_rx_next;
static uint16_t g_tx_next;
static bool g_ready;

static inline uint32_t reg_read(uint32_t offset) {
    return g_regs[offset / 4];
}

static inline void reg_write(uint32_t offset, uint32_t value) {
    g_regs[offset / 4] = value;
    (void)g_regs[E1000_REG_STATUS / 4];
}

static uint64_t virt_to_phys(const void* ptr) {
    return (uint64_t)ptr - MmGetHhdmOffset();
}

static void delay_short(void) {
    for (volatile uint32_t i = 0; i < 100000; i++) __asm__ volatile("pause");
}

static bool init_e1000(const PCI_DEVICE_INFO* dev) {
    uint32_t bar0 = dev->bars[0];
    if ((bar0 & 1U) || bar0 == 0 || bar0 == 0xFFFFFFFFU) return false;
    uint64_t mmio_phys = (uint64_t)(bar0 & ~0xFU);
    if ((bar0 & 6U) == 4U) mmio_phys |= (uint64_t)dev->bars[1] << 32;
    if (mmio_phys == 0) return false;

    /* Enable BAR decoding first. Keep bus mastering off until all DMA buffers
       are allocated, initialized, and their addresses are ready to publish. */
    uint32_t command_status;
    if (!PciReadConfig32(dev, 0x04, &command_status)) return false;
    uint16_t command = (uint16_t)command_status | (1U << 1);
    if (!PciWriteConfig32(dev, 0x04, command)) return false;
    volatile void* mmio_mapping = NULL;
    if (!MmMapDeviceMemory(mmio_phys, 0x6000, &mmio_mapping)) {
        HalPrintf("[E1000] Could not map register BAR as uncached MMIO.\n");
        return false;
    }
    g_regs = (volatile uint32_t*)mmio_mapping;

    reg_write(E1000_REG_IMC, 0xFFFFFFFFU);
    reg_write(E1000_REG_CTRL, reg_read(E1000_REG_CTRL) | (1U << 26));
    delay_short();
    reg_write(E1000_REG_IMC, 0xFFFFFFFFU);

    uint32_t ral = reg_read(E1000_REG_RAL0);
    uint32_t rah = reg_read(E1000_REG_RAH0);
    g_mac[0] = (uint8_t)ral;
    g_mac[1] = (uint8_t)(ral >> 8);
    g_mac[2] = (uint8_t)(ral >> 16);
    g_mac[3] = (uint8_t)(ral >> 24);
    g_mac[4] = (uint8_t)rah;
    g_mac[5] = (uint8_t)(rah >> 8);
    if ((rah & (1U << 31)) == 0) {
        HalPrintf("[E1000] No valid receive MAC address in RAL/RAH.\n");
        return false;
    }

    uint64_t rx_ring_phys = 0;
    uint64_t tx_ring_phys = 0;
    uint64_t rx_buf_phys = 0;
    uint64_t tx_buf_phys = 0;
    rx_ring_phys = MmAllocContiguousPages(1);
    if (!rx_ring_phys) goto dma_alloc_failed;
    tx_ring_phys = MmAllocContiguousPages(E1000_TX_PAGES);
    if (!tx_ring_phys) goto dma_alloc_failed;
    rx_buf_phys = MmAllocContiguousPages(E1000_RX_PAGES);
    if (!rx_buf_phys) goto dma_alloc_failed;
    /* 16 descriptors each own a 2048-byte slot: allocate the full 32 KiB. */
    tx_buf_phys = MmAllocContiguousPages(E1000_TX_PAGES);
    if (!tx_buf_phys) goto dma_alloc_failed;
    g_rx_ring = (E1000_RX_DESC*)(rx_ring_phys + MmGetHhdmOffset());
    g_tx_ring = (E1000_TX_DESC*)(tx_ring_phys + MmGetHhdmOffset());
    g_rx_buffers = (uint8_t*)(rx_buf_phys + MmGetHhdmOffset());
    g_tx_buffers = (uint8_t*)(tx_buf_phys + MmGetHhdmOffset());

    for (uint16_t i = 0; i < E1000_RING_COUNT; i++) {
        g_rx_ring[i].address = rx_buf_phys + (uint64_t)i * E1000_BUFFER_SIZE;
        g_rx_ring[i].status = 0;
        g_tx_ring[i].status = E1000_TXD_DD;
    }

    if (!PciReadConfig32(dev, 0x04, &command_status) ||
        !PciWriteConfig32(dev, 0x04,
            (uint16_t)command_status | (1U << 1) | (1U << 2)))
        goto dma_alloc_failed;

    reg_write(E1000_REG_RDBAL, (uint32_t)rx_ring_phys);
    reg_write(E1000_REG_RDBAH, (uint32_t)(rx_ring_phys >> 32));
    reg_write(E1000_REG_RDLEN, E1000_RING_COUNT * sizeof(E1000_RX_DESC));
    reg_write(E1000_REG_RDH, 0);
    reg_write(E1000_REG_RDT, E1000_RING_COUNT - 1);
    reg_write(E1000_REG_TDBAL, (uint32_t)tx_ring_phys);
    reg_write(E1000_REG_TDBAH, (uint32_t)(tx_ring_phys >> 32));
    reg_write(E1000_REG_TDLEN, E1000_RING_COUNT * sizeof(E1000_TX_DESC));
    reg_write(E1000_REG_TDH, 0);
    reg_write(E1000_REG_TDT, 0);
    reg_write(E1000_REG_TIPG, 10 | (8U << 10) | (6U << 20));
    reg_write(E1000_REG_TCTL, (1U << 1) | (1U << 3) | (15U << 4) | (64U << 12));
    reg_write(E1000_REG_RCTL, (1U << 1) | (1U << 15) | (1U << 26));
    g_rx_next = 0;
    g_tx_next = 0;
    g_ready = true;
    return true;

dma_alloc_failed:
    if (tx_buf_phys) MmFreeContiguousPages(tx_buf_phys, E1000_TX_PAGES);
    if (rx_buf_phys) MmFreeContiguousPages(rx_buf_phys, E1000_RX_PAGES);
    if (tx_ring_phys) MmFreeContiguousPages(tx_ring_phys, E1000_TX_PAGES);
    if (rx_ring_phys) MmFreeContiguousPages(rx_ring_phys, 1);
    return false;
}

bool DrvNetInit(void) {
    g_ready = false;
    for (uint16_t i = 0; i < PciGetDeviceCount(); i++) {
        const PCI_DEVICE_INFO* dev = PciGetDevice(i);
        if (!dev || dev->vendor_id != E1000_VENDOR_ID || dev->device_id != E1000_DEVICE_ID)
            continue;
        if (!init_e1000(dev)) {
            HalPrintf("[E1000] Device found but initialization failed.\n");
            return false;
        }
        HalPrintf("[E1000] QEMU 82540EM ready; MAC %02x:%02x:%02x:%02x:%02x:%02x.\n",
                  g_mac[0], g_mac[1], g_mac[2], g_mac[3], g_mac[4], g_mac[5]);
        return true;
    }
    HalPrintf("[E1000] No Intel 82540EM found (QEMU -device e1000).\n");
    return false;
}

bool DrvNetIsReady(void) { return g_ready; }

bool DrvNetGetMac(uint8_t mac[6]) {
    if (!g_ready || !mac) return false;
    memcpy(mac, g_mac, sizeof(g_mac));
    return true;
}

bool DrvNetSendFrame(const void* frame, uint16_t length) {
    if (!g_ready || !frame || length < 14 || length > E1000_BUFFER_SIZE) return false;
    volatile E1000_TX_DESC* desc = &g_tx_ring[g_tx_next];
    for (uint32_t spin = 0; spin < 1000000 && !(desc->status & E1000_TXD_DD); spin++)
        __asm__ volatile("pause");
    if (!(desc->status & E1000_TXD_DD)) return false;
    uint8_t* tx_buffer = &g_tx_buffers[(size_t)g_tx_next * E1000_BUFFER_SIZE];
    memcpy(tx_buffer, frame, length);
    desc->address = virt_to_phys(tx_buffer);
    desc->length = length;
    desc->cso = 0;
    desc->command = E1000_TXD_EOP | E1000_TXD_IFCS | E1000_TXD_RS;
    desc->status = 0;
    g_tx_next = (uint16_t)((g_tx_next + 1) % E1000_RING_COUNT);
    __asm__ volatile ("" ::: "memory");
    reg_write(E1000_REG_TDT, g_tx_next);
    return true;
}

bool DrvNetReceiveFrame(void* frame, uint16_t capacity, uint16_t* length) {
    if (!g_ready || !frame || !length) return false;
    volatile E1000_RX_DESC* desc = &g_rx_ring[g_rx_next];
    if (!(desc->status & E1000_RXD_DD)) return false;
    __asm__ volatile ("" ::: "memory");
    uint16_t received = desc->length;
    bool valid = received >= 14 && received <= capacity && desc->errors == 0;
    if (valid) memcpy(frame, &g_rx_buffers[(size_t)g_rx_next * E1000_BUFFER_SIZE], received);
    *length = valid ? received : 0;
    desc->status = 0;
    reg_write(E1000_REG_RDT, g_rx_next);
    g_rx_next = (uint16_t)((g_rx_next + 1) % E1000_RING_COUNT);
    return valid;
}
