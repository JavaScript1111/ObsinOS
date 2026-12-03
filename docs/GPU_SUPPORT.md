# GPU support status

## Current stage: PCI discovery only

The kernel scans PCI configuration space through x86 configuration mechanism #1 before enabling interrupts. It records up to 256 PCI functions, their class/vendor/device and subsystem IDs, and raw BAR values. Display-class functions are reported on the serial console, including Intel, AMD/ATI, and NVIDIA vendor IDs. The PCI device list and aligned 32-bit configuration accessors are available to future device drivers.

This is **not a GPU driver**: it does not map BARs, allocate DMA memory, load firmware, program display modes, submit GPU commands, or accelerate LVGL. The current desktop continues to render through the Limine framebuffer using the CPU. Detection is limited to the legacy PCI configuration mechanism #1; ACPI MCFG/ECAM is not implemented.

## Driver roadmap

GPU support must be added and tested per hardware generation, not only vendor. A laptop may use an Intel or AMD integrated GPU for display output while a discrete NVIDIA GPU is present for rendering. Each driver needs its own device-ID coverage, firmware and memory-management support, and hardware testing. No Intel, AMD, or NVIDIA acceleration is claimed until those pieces exist and are verified.
