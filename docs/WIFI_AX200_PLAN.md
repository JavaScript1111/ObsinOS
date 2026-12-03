# Intel AX200: path to working Internet

## Goal and acceptance criteria

Target hardware is the Intel Wi-Fi 6 AX200 PCI function `8086:2723` in a bare-metal ObsinOS boot. The first supported network profile is WPA2-Personal/CCMP on 2.4 or 5 GHz, IPv4 DHCP and DNS, then the existing lwIP HTTP/verified-HTTPS client. WPA3, enterprise Wi-Fi, roaming, power management, and arbitrary Wi-Fi adapters are explicitly out of scope for the first usable release.

The feature is **not complete** until the AX200 associates with a real router, obtains IPv4 configuration, resolves a DNS name, and fetches a certificate-validated HTTPS page on the target computer. A detected PCI ID, firmware file, crypto test, or DHCP lease alone is not success.

## Milestones

### 0. Target and upper-stack groundwork — done

- Keep the existing QEMU e1000/lwIP path as a wired regression path.
- Detect AX200 PCI ID `8086:2723`.
- Reuse the existing mbedTLS implementation for WPA2 cryptographic operations.
- Preserve truthful UI states: wired, adapter detected, firmware staged, radio ready, associated, DHCP/DNS, Internet check.

### 1. Firmware delivery and validation — implemented, not hardware-validated

- Limine module handoff for `iwlwifi-cc-a0-77.ucode`; ISO and HDD image builders accept `AX200_FIRMWARE=/path/to/iwlwifi-cc-a0-77.ucode` and add it to Limine modules. This supplies the kernel with the file only; it does not load firmware into AX200.
- Validate the Intel TLV container, API version 77, bounds/padding, and runtime/init payloads; retain Linux-compatible CPU1/CPU2 and paging separator records as zero-length section metadata for the future context-info image builder.
- Known-answer/container tests: `make test-wpa2`, `make test-iwl-fw`.
- This does **not** upload firmware or establish a running radio.

### 2. AX200 PCIe bring-up and firmware boot — partially implemented, not hardware-validated

- `make linux-iwlwifi-ref` creates a sparse upstream Linux checkout under `build/linux-iwlwifi` for protocol/reference work. Linux's `iwlwifi` driver depends on kernel PCI/DMA, interrupt, workqueue, firmware-loader, mac80211/cfg80211, and skb APIs; cloning it does not make that driver runnable in this freestanding kernel, so it is not linked into the OS.
- AX200 PCI BAR0 memory decoding and uncached MMIO mapping are implemented, as are PCI ownership, CSR/APM clock/access requests, and a hardware RF-kill check. PCI bus mastering remains deliberately disabled until queues and DMA ownership are ready.
- Added bounded contiguous physical-page allocation below a DMA address ceiling, with a host vector test (`make test-dma-pmm`).
- Firmware parsing/staging is connected to the detected AX200. “Staged” means validated sections (including CPU/paging separators) are copied into contiguous DMA-safe physical buffers below 4 GiB. The Linux-referenced Gen2 context-info v1 builder separates LMAC, UMAC, and paging addresses and fills version/control, RX, command-queue, and DRAM-map fields. `IwlAx200PrepareContext()` assembles low-address 256-entry RX free/used rings, 4 KiB RX buffers, a command TFD ring, and a context-info buffer.
- The current unvalidated boot attempt enables PCI memory decoding/bus mastering, masks host interrupts (there is no AX200 ISR), clears pending CSR causes, publishes the context-info DMA address, and writes `CPU_INIT_RUN`. `IwlAx200PollFirmware()` checks CSR RF-kill/error/ALIVE bits. Host fake-backend vectors cover the intended sequence, but not actual device behavior.
- The CSR ALIVE bit is treated only as a boot interrupt, not as proof of firmware readiness. A bounded Gen2 RX completion consumer extracts `UCODE_ALIVE_NTFY`, validates status (`0xCAFE`), times out after 15 seconds, and copies RX events into a 16-entry software queue. It recycles completed buffer IDs into the free ring, reserves one sentinel slot, and advances the aligned RFH producer pointer. A host-command submission primitive writes one-buffer Gen2 TFDs, rings the 32-entry queue-0 write pointer, and releases command slots when matching response sequence IDs arrive; fake-backend vectors cover descriptor construction, submission, and completion correlation. Firmware initialization commands and full command-specific response handling are not implemented.
- Still confirm BAR layout, device revision, subsystem identity, power/reset and context-publication sequence on physical AX200 hardware; implement init/NVM/PHY sequencing, robust event/status handling, and actual hardware validation with bounded timeouts and useful failure reasons.
- Test on physical AX200 hardware; a kernel link and host-side fake CSR tests cannot establish hardware firmware boot.

### 3. Radio configuration and management frames

- Read required NVM/OTP and regulatory/PHY information safely; use the device's MAC address.
- Handle RF-kill state, init/NVM/PHY command sequencing, command-specific responses, and robust event dispatch on top of the low-level host-command queue.
- Added a bounded Beacon/Probe Response parser for BSSID, SSID, privacy, and WPA2-PSK/CCMP RSN suite selection, plus 2.4/5 GHz channel-to-frequency conversion. `make test-wifi-scan` exercises valid beacons/probe responses and malformed/truncated IE rejection. This is a portable slice based on the Linux `net/wireless` BSS/scan behavior in `linux-master.zip`, not a radio scanner and not connected to AX200 RX.
- Still implement init/NVM/PHY firmware command sequences, scan, expose APs, and connect to an open AP before encrypted networks.

### 4. WPA2-Personal/CCMP supplicant

- Use the current tested PBKDF2-HMAC-SHA1 PMK, PTK PRF, and EAPOL MIC helpers.
- Implemented a bounded WPA2-PSK EAPOL M1–M4 supplicant for descriptor version 2/CCMP-128 in `src/net/wpa2.c`: M1 replay/ANonce checks, PMK/PTK derivation, M2/M4 response generation, M3 MIC and replay validation, AES key unwrap, and GTK KDE extraction. It supports a fail-closed SNonce generator using the kernel mbedTLS entropy hook (CPU RDRAND in this build) as well as explicit test injection. The caller must validate the source BSSID and install returned keys into the radio.
- Implemented software CCMP-128 data-frame encryption/authentication/decryption and a 64-packet replay window. `make test-wpa2` exercises PMK/PTK/MIC known-answer vectors, synthetic M1–M4 + GTK unwrap, CCMP round-trip, bad-tag rejection/key clearing, and replay/reorder behavior.
- Still required before this can join a real AP: connect the supplicant and per-TID replay state to an actual radio TX/RX path; implement timeouts/retries and radio key installation; verify against packet captures and hardware. Host synthetic vectors do not prove AP interoperability. WPA3/SAE is a separate project.

### 5. Connect Wi-Fi to lwIP

- Added `src/net/wifi_netif.c` for RFC1042 802.11/Ethernet conversion and `src/net/wifi_lwip.c` for a WPA2-protected lwIP netif callback boundary: TX maps lwIP Ethernet frames to To-DS/CCMP, RX authenticates CCMP, applies per-key/per-TID replay windows, maps From-DS SNAP frames to Ethernet, and feeds lwIP. The interface requires a real radio TX callback and remains link-down until association/keys are reported.
- Still connect the actual AX200 driver to those callbacks and verify DHCP, DNS, default routing, and HTTPS on hardware. The adapter boundary compiles, but has not been exercised with a live radio or QEMU Wi-Fi device.

### 6. Credentials UI and end-to-end release gate

- Add SSID list, security indication, masked WPA2 password entry, cancel/retry, and RAM-only credentials; never log the password.
- Test correct/wrong passwords, open AP, 2.4/5 GHz, DHCP/DNS/router failures, disconnect/reconnect, and reboot behavior on the actual AX200 computer.
- Verify an HTTPS page through the existing certificate-validation path. Only then mark “Internet connected.”

## Current truthful status

Milestone 0 is complete. Milestone 1 has code and host-side structural tests, but its firmware-module path has not been exercised in a booted image. Milestone 2 has PCI BAR mapping, CSR/APM power-up, RF-kill detection, DMA-safe firmware staging, context/RX/command-ring construction, context publication, a CPU_INIT_RUN request, CSR polling, firmware ALIVE parsing, RX-buffer recycling, and a bounded queue-0 host-command submit/response-correlation primitive. These changes pass host vectors and compile, but have not been tested on an AX200; firmware init/NVM/PHY sequencing, scan/connect, 802.11 data TX/RX, and hardware validation remain missing. Milestones 3–6 remain unfinished. The AX200 does not currently provide Internet access in ObsinOS.
