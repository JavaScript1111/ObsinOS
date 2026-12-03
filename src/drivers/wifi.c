#include "../include/drivers.h"
#include "../include/pci.h"
#include "../include/hal.h"
#include "../include/rtl.h"
#include "../include/iwl_fw.h"
#include "../include/iwl_ax200.h"

#define INTEL_VENDOR_ID 0x8086
#define INTEL_AX200_DEVICE_ID 0x2723
#define AX200_FW_NAME "iwlwifi-cc-a0-77.ucode"
#define AX200_FW_MAX_SIZE (16U * 1024U * 1024U)

static bool g_ax200_present;
static const uint8_t* g_ax200_firmware;
static size_t g_ax200_firmware_size;
static IWL_AX200_DEVICE g_ax200_device;

static bool path_ends_with(const char* path, const char* suffix) {
    if (!path || !suffix) return false;
    size_t path_len = strlen(path);
    size_t suffix_len = strlen(suffix);
    return path_len >= suffix_len &&
           memcmp(path + path_len - suffix_len, suffix, suffix_len) == 0;
}

void DrvWifiInit(const struct limine_module_response* modules) {
    g_ax200_present = false;
    g_ax200_firmware = NULL;
    g_ax200_firmware_size = 0;

    for (uint16_t i = 0; i < PciGetDeviceCount(); i++) {
        const PCI_DEVICE_INFO* device = PciGetDevice(i);
        if (!device || device->vendor_id != INTEL_VENDOR_ID ||
            device->device_id != INTEL_AX200_DEVICE_ID) continue;
        g_ax200_present = true;
        HalPrintf("[WIFI] Intel AX200 detected at PCI %02x:%02x.%u (8086:2723).\n",
                  device->bus, device->device, device->function);
        if (IwlAx200Attach(&g_ax200_device, device)) {
            (void)IwlAx200PowerUp(&g_ax200_device);
        }
        break;
    }

    if (g_ax200_present && modules && modules->modules) {
        for (uint64_t i = 0; i < modules->module_count; i++) {
            const struct limine_file* file = modules->modules[i];
            if (!file || !file->address || file->size == 0 ||
                file->size > AX200_FW_MAX_SIZE || !path_ends_with(file->path, AX200_FW_NAME))
                continue;
            IWL_FW_INFO firmware_info;
            const uint8_t* image = (const uint8_t*)file->address;
            if (!IwlFirmwareValidateAx200(image, (size_t)file->size, &firmware_info)) {
                HalPrintf("[WIFI] Refusing AX200 firmware module: invalid TLV container, API, or image sections.\n");
                continue;
            }
            g_ax200_firmware = image;
            g_ax200_firmware_size = (size_t)file->size;
            if (g_ax200_device.state == IWL_AX200_MAPPED ||
                g_ax200_device.state == IWL_AX200_POWERED) {
                if (IwlAx200StageFirmware(&g_ax200_device, image,
                                          (size_t)file->size) &&
                    g_ax200_device.state == IWL_AX200_FIRMWARE_STAGED &&
                    IwlAx200PrepareContext(&g_ax200_device, false)) {
                    (void)IwlAx200StartFirmware(&g_ax200_device);
                }
            }
            HalPrintf("[WIFI] AX200 firmware container validated: API=%u build=%u TLVs=%u (%llu bytes).\n",
                      (firmware_info.version >> 8) & 0xffU, firmware_info.build,
                      firmware_info.tlv_count, file->size);
            break;
        }
    }

    if (!g_ax200_present) {
        HalPrintf("[WIFI] Intel AX200 not detected.\n");
    } else if (!g_ax200_firmware) {
        HalPrintf("[WIFI] AX200 firmware %s is missing; the adapter cannot be initialized.\n",
                  AX200_FW_NAME);
    }
    HalPrintf("[WIFI] AX200 CSR power-up, API-77 DMA staging, Gen2 context/RX rings, firmware-loader start, RX recycling, and bounded host-command queue submission/response tracking are implemented; NVM/PHY initialization, command sequencing, 802.11 TX/RX, association, and Internet remain incomplete.\n");
}

void DrvWifiPoll(void) {
    if (g_ax200_device.state == IWL_AX200_FIRMWARE_BOOTING ||
        g_ax200_device.state == IWL_AX200_FIRMWARE_ALIVE_IRQ ||
        g_ax200_device.state == IWL_AX200_FIRMWARE_ALIVE) {
        (void)IwlAx200PollFirmware(&g_ax200_device);
    }
}

bool DrvWifiAx200Present(void) {
    return g_ax200_present;
}

bool DrvWifiGetAx200Firmware(const uint8_t** data, size_t* size) {
    if (!g_ax200_present || !g_ax200_firmware || !data || !size) return false;
    *data = g_ax200_firmware;
    *size = g_ax200_firmware_size;
    return true;
}

const char* DrvWifiAx200Status(void) {
    switch (g_ax200_device.state) {
        case IWL_AX200_MAPPED: return "PCI mapped";
        case IWL_AX200_POWERED: return "radio powered";
        case IWL_AX200_FIRMWARE_STAGED: return "firmware staged";
        case IWL_AX200_CONTEXT_READY: return "DMA context ready";
        case IWL_AX200_FIRMWARE_BOOTING: return "firmware booting";
        case IWL_AX200_FIRMWARE_ALIVE_IRQ: return "waiting for firmware ALIVE";
        case IWL_AX200_FIRMWARE_ALIVE:
            return "firmware alive; network not connected";
        case IWL_AX200_FAILED: return "initialization failed";
        case IWL_AX200_DETACHED:
        default: return "driver not initialized";
    }
}
