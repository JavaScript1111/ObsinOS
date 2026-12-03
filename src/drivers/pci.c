#include "../include/pci.h"
#include "../include/hal.h"

#define PCI_CONFIG_ADDRESS 0x0CF8
#define PCI_CONFIG_DATA    0x0CFC
#define PCI_BUS_COUNT      256
#define PCI_DEVICE_COUNT   32
#define PCI_FUNCTION_COUNT 8

static PCI_DEVICE_INFO g_pci_devices[PCI_MAX_RECORDED_DEVICES];
static uint16_t g_pci_device_count;
static uint32_t g_pci_total_count;
static uint32_t g_pci_display_count;

static bool pci_bdf_valid(uint8_t device, uint8_t function, uint8_t offset) {
    return device < PCI_DEVICE_COUNT && function < PCI_FUNCTION_COUNT &&
           offset <= 0xFC && (offset & 3U) == 0;
}

static uint32_t pci_config_read(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset) {
    uint32_t address = 0x80000000U |
                       ((uint32_t)bus << 16) |
                       ((uint32_t)device << 11) |
                       ((uint32_t)function << 8) |
                       (uint32_t)(offset & 0xFCU);
    HalOutPort32(PCI_CONFIG_ADDRESS, address);
    return HalInPort32(PCI_CONFIG_DATA);
}

static void pci_config_write(uint8_t bus, uint8_t device, uint8_t function,
                             uint8_t offset, uint32_t value) {
    uint32_t address = 0x80000000U |
                       ((uint32_t)bus << 16) |
                       ((uint32_t)device << 11) |
                       ((uint32_t)function << 8) |
                       (uint32_t)(offset & 0xFCU);
    HalOutPort32(PCI_CONFIG_ADDRESS, address);
    HalOutPort32(PCI_CONFIG_DATA, value);
}

static const char* pci_vendor_name(uint16_t vendor_id) {
    switch (vendor_id) {
        case 0x8086: return "Intel";
        case 0x1002: return "AMD/ATI";
        case 0x10DE: return "NVIDIA";
        default:     return "Unknown";
    }
}

static void pci_record_function(uint8_t bus, uint8_t device, uint8_t function,
                                uint32_t vendor_device) {
    PCI_DEVICE_INFO info = {0};
    uint32_t class_revision = pci_config_read(bus, device, function, 0x08);
    uint32_t header = pci_config_read(bus, device, function, 0x0C);
    uint8_t header_type = (uint8_t)((header >> 16) & 0x7FU);

    info.bus = bus;
    info.device = device;
    info.function = function;
    info.vendor_id = (uint16_t)(vendor_device & 0xFFFFU);
    info.device_id = (uint16_t)(vendor_device >> 16);
    info.revision_id = (uint8_t)(class_revision & 0xFFU);
    info.programming_interface = (uint8_t)((class_revision >> 8) & 0xFFU);
    info.subclass = (uint8_t)((class_revision >> 16) & 0xFFU);
    info.class_code = (uint8_t)(class_revision >> 24);
    info.header_type = header_type;

    /* Type 0 is an endpoint, including the integrated and discrete GPUs. */
    if (header_type == 0) {
        uint32_t subsystem = pci_config_read(bus, device, function, 0x2C);
        info.subsystem_vendor_id = (uint16_t)(subsystem & 0xFFFFU);
        info.subsystem_id = (uint16_t)(subsystem >> 16);
        for (uint8_t bar = 0; bar < 6; bar++) {
            info.bars[bar] = pci_config_read(bus, device, function,
                                             (uint8_t)(0x10U + bar * 4U));
        }
    } else if (header_type == 1) {
        /* A PCI-to-PCI bridge exposes two BARs. */
        info.bars[0] = pci_config_read(bus, device, function, 0x10);
        info.bars[1] = pci_config_read(bus, device, function, 0x14);
    }

    g_pci_total_count++;
    if (info.class_code == PCI_CLASS_DISPLAY) {
        g_pci_display_count++;
        HalPrintf("[PCI] Display %02x:%02x.%u %s %04x:%04x class=%02x:%02x prog=%02x rev=%02x\n",
                  bus, device, function, pci_vendor_name(info.vendor_id),
                  info.vendor_id, info.device_id, info.class_code, info.subclass,
                  info.programming_interface, info.revision_id);
        if (info.subsystem_vendor_id != 0 || info.subsystem_id != 0) {
            HalPrintf("      subsystem=%04x:%04x\n",
                      info.subsystem_vendor_id, info.subsystem_id);
        }
    }

    if (g_pci_device_count < PCI_MAX_RECORDED_DEVICES) {
        g_pci_devices[g_pci_device_count++] = info;
    }
}

void PciEnumerate(void) {
    g_pci_device_count = 0;
    g_pci_total_count = 0;
    g_pci_display_count = 0;

    HalPrintf("[PCI] Scanning buses using PCI configuration mechanism #1...\n");
    for (uint16_t bus = 0; bus < PCI_BUS_COUNT; bus++) {
        for (uint8_t device = 0; device < PCI_DEVICE_COUNT; device++) {
            uint32_t function0 = pci_config_read((uint8_t)bus, device, 0, 0x00);
            uint16_t vendor_id = (uint16_t)(function0 & 0xFFFFU);
            if (vendor_id == 0xFFFFU || vendor_id == 0x0000U) continue;

            pci_record_function((uint8_t)bus, device, 0, function0);
            uint8_t header_type = (uint8_t)((pci_config_read((uint8_t)bus, device, 0, 0x0C) >> 16) & 0xFFU);
            if ((header_type & 0x80U) == 0) continue;

            for (uint8_t function = 1; function < PCI_FUNCTION_COUNT; function++) {
                uint32_t vendor_device = pci_config_read((uint8_t)bus, device, function, 0x00);
                vendor_id = (uint16_t)(vendor_device & 0xFFFFU);
                if (vendor_id == 0xFFFFU || vendor_id == 0x0000U) continue;
                pci_record_function((uint8_t)bus, device, function, vendor_device);
            }
        }
    }

    HalPrintf("[PCI] Scan complete: %u functions (%u display controller(s)); recorded %u.\n",
              g_pci_total_count, g_pci_display_count, g_pci_device_count);
    if (g_pci_display_count == 0) {
        HalPrintf("[PCI] No display controller found through mechanism #1; this is discovery only, not a GPU driver.\n");
    }
    if (g_pci_total_count > g_pci_device_count) {
        HalPrintf("[PCI] Device table full; %u function(s) not stored.\n",
                  g_pci_total_count - g_pci_device_count);
    }
}

uint16_t PciGetDeviceCount(void) {
    return g_pci_device_count;
}

const PCI_DEVICE_INFO* PciGetDevice(uint16_t index) {
    if (index >= g_pci_device_count) return NULL;
    return &g_pci_devices[index];
}

bool PciReadConfig32(const PCI_DEVICE_INFO* device, uint8_t offset, uint32_t* value) {
    if (!device || !value || !pci_bdf_valid(device->device, device->function, offset)) return false;
    *value = pci_config_read(device->bus, device->device, device->function, offset);
    return true;
}

bool PciWriteConfig32(const PCI_DEVICE_INFO* device, uint8_t offset, uint32_t value) {
    if (!device || !pci_bdf_valid(device->device, device->function, offset)) return false;
    pci_config_write(device->bus, device->device, device->function, offset, value);
    return true;
}

bool PciReadConfig16(const PCI_DEVICE_INFO* device, uint8_t offset, uint16_t* value) {
    if (!device || !value || offset > 0xFE || (offset & 1U) != 0 ||
        !pci_bdf_valid(device->device, device->function,
                       (uint8_t)(offset & 0xFCU))) return false;
    uint32_t dword = pci_config_read(device->bus, device->device,
                                    device->function, (uint8_t)(offset & 0xFCU));
    *value = (uint16_t)(dword >> ((offset & 2U) * 8U));
    return true;
}

bool PciWriteConfig16(const PCI_DEVICE_INFO* device, uint8_t offset, uint16_t value) {
    if (!device || offset > 0xFE || (offset & 1U) != 0 ||
        !pci_bdf_valid(device->device, device->function,
                       (uint8_t)(offset & 0xFCU))) return false;
    uint32_t address = 0x80000000U |
                       ((uint32_t)device->bus << 16) |
                       ((uint32_t)device->device << 11) |
                       ((uint32_t)device->function << 8) |
                       (uint32_t)(offset & 0xFCU);
    HalOutPort32(PCI_CONFIG_ADDRESS, address);
    HalOutPort16((uint16_t)(PCI_CONFIG_DATA + (offset & 2U)), value);
    return true;
}
