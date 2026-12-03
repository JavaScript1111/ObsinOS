#ifndef OBSINOS_PCI_H
#define OBSINOS_PCI_H

#include "types.h"

#define PCI_CLASS_DISPLAY 0x03
#define PCI_MAX_RECORDED_DEVICES 256

typedef struct {
    uint8_t  bus;
    uint8_t  device;
    uint8_t  function;
    uint8_t  revision_id;
    uint8_t  programming_interface;
    uint8_t  subclass;
    uint8_t  class_code;
    uint8_t  header_type;
    uint16_t vendor_id;
    uint16_t device_id;
    uint16_t subsystem_vendor_id;
    uint16_t subsystem_id;
    uint32_t bars[6];
} PCI_DEVICE_INFO;

/* Scan PCI configuration mechanism #1 and record detected functions. */
void PciEnumerate(void);
uint16_t PciGetDeviceCount(void);
const PCI_DEVICE_INFO* PciGetDevice(uint16_t index);

/* Access the first 256 bytes of conventional PCI configuration space. */
bool PciReadConfig32(const PCI_DEVICE_INFO* device, uint8_t offset, uint32_t* value);
bool PciWriteConfig32(const PCI_DEVICE_INFO* device, uint8_t offset, uint32_t value);
/* Safe 16-bit command-register access; writes keep W1C status bits clear. */
bool PciReadConfig16(const PCI_DEVICE_INFO* device, uint8_t offset, uint16_t* value);
bool PciWriteConfig16(const PCI_DEVICE_INFO* device, uint8_t offset, uint16_t value);

#endif
