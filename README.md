# ObsinOS (x86_64)

A 64-bit `x86_64` freestanding operating system built on **Limine v8.x** + **LVGL v8.3**, combining an NT-style higher-half kernel with the desktop shell, hardware drivers, FAT12 persistence, and applications inspired by [ObsinOS](https://github.com/ehekufa/ObsinOS).

## Features
- **64-bit Higher-Half Kernel**: GDT/TSS, 256-vector IDT, PIC/APIC, 1000 Hz PIT, CMOS RTC clock, ACPI `_S5_` power-off, physical/virtual memory managers, and 16 MB kernel pool.
- **Hardware Drivers**: PS/2 keyboard (`0xE0`/`0xE1` + polling fallback), IntelliMouse wheel & 8042 retry, PC Speaker sequencer (`0x61`), ATA PIO LBA28 IDE disk, 32-bit Limine framebuffer.
- **Storage & Persistence**: RAM-disk (`C:\`), writable **FAT12** on IDE drive, and checksummed **`CONFIG.CFG`** for theme, brightness, and audio preferences.
- **Windows-inspired desktop & 4 built-in apps**: movable app windows with full-screen mode, Lock Screen, Start Menu with Live Tiles, Control Center, 4 themes (`Dark`, `Green`, `Amber`, `Mono`), plus **Notepad**, **Terminal**, **Snake**, and **Settings**. A small centered `+` restores a full-screen window.

## Build
```bash
make deps
make -j$(nproc) elf
make test
make iso hdd
# Optional end-to-end QEMU Internet check (requires QEMU and outbound access)
make qemu-internet-test
```

See [ARCHITECTURE.md](ARCHITECTURE.md) for full architecture and QEMU instructions.

## Wallpaper
The generated desktop wallpaper is available at [assets/obsinos-wallpaper.png](assets/obsinos-wallpaper.png).

## Downloading the bootable images
The GitHub Actions artifact named `obsinos-boot-images` downloads as a ZIP archive. Extract it before use. Choose `obsinos.iso` as a virtual CD/DVD image in a standard emulator, or attach `obsinos.img` as the hard disk image in v86. Do not boot the ZIP archive itself.
