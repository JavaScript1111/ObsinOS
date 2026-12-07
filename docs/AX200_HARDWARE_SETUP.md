# AX200 hardware validation prerequisites

This is a provisioning and test checklist, not a claim that AX200 Wi-Fi is usable. The current driver can stage firmware, prepare/publish boot DMA context, request `CPU_INIT_RUN`, poll CSR status, and minimally parse an RX completion to validate the firmware ALIVE status field. It recycles completed RX buffer IDs in the software free ring, configures NVM/PHY through an unverified command state machine, and has a limited passive 2.4 GHz scan command/result path with host-tested payload and synthetic RX vectors. None of those firmware/radio behaviors has been validated on hardware. Association, packet data transport, key installation, and a working Wi-Fi credentials UI are not implemented. Do not use this guide as evidence of an Internet connection.

## What must be supplied outside this repository

1. A physical test computer with an Intel AX200 (`8086:2723`) installed and bootable with ObsinOS. Record PCI revision/subsystem IDs and the exact AX200 module/board configuration; do not infer these from the vendor/device ID alone.
2. A trusted, locally obtained `iwlwifi-cc-a0-77.ucode` firmware file compatible with this driver's API-77 validation path. Verify its source and the applicable firmware redistribution terms. The binary is intentionally not checked into this repository.
3. A WPA2-Personal/CCMP test access point with IPv4 DHCP, DNS, and Internet uplink. Keep its SSID and passphrase out of Git, logs, screenshots, and bug reports. The current OS has no Wi-Fi credential-entry UI, so the passphrase cannot yet be entered through a supported AX200 connection workflow.
4. A serial console or other reliable way to capture kernel boot logs and results from the target.

## Build an image with the local firmware file

From the repository root, use an absolute path to the firmware file:

```sh
make -j4 elf
make iso AX200_FIRMWARE=/absolute/path/to/iwlwifi-cc-a0-77.ucode
```

For the HDD image, use:

```sh
make hdd AX200_FIRMWARE=/absolute/path/to/iwlwifi-cc-a0-77.ucode
```

The image rules add the firmware as a Limine module named `iwlwifi-cc-a0-77.ucode`; the kernel validates the container before staging. Supplying the file does not establish that the microcode boots or that the AX200 is supported by the current incomplete driver. Keep the firmware outside source control unless its license and repository policy explicitly permit redistribution.

## Hardware test record

Do not report “Wi-Fi ready” or “Internet connected” based only on a PCI detection message, accepted firmware container, DMA setup, CSR ALIVE bit, or DHCP lease. For every test, record:

- ObsinOS revision/build, firmware version/hash, AX200 PCI IDs/revision, and boot mode.
- Whether context publication and `CPU_INIT_RUN` completed; CSR status and any reset/error/RF-kill messages.
- Whether a firmware `UCODE_ALIVE_NTFY` was received and its status field decoded (full RX/event handling remains incomplete).
- Association state/BSSID, WPA2 handshake result, assigned IP/default route/DNS server, DNS lookup result, and successful certificate-validated HTTPS fetch.
- Whether the passphrase was entered locally; never put it in the test record.

The end-to-end acceptance gate is a successful WPA2 association, IPv4 configuration, DNS lookup, and certificate-validated HTTPS request on this physical AX200 computer. Until the missing radio transport and configuration path are implemented and that test passes, use the QEMU e1000 path only as the wired-network regression path; it does not test AX200.
