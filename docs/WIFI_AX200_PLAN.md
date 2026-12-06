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
- The CSR ALIVE bit is treated only as a boot interrupt, not as proof of firmware readiness. A bounded Gen2 RX completion consumer extracts `UCODE_ALIVE_NTFY`, validates status (`0xCAFE`), times out after 15 seconds, and copies RX events into a 16-entry software queue. It recycles completed buffer IDs into the free ring, reserves one sentinel slot, and advances the aligned RFH producer pointer; fake-backend vectors cover ring wrap/reuse.
- A minimal Gen2 wide host-command path now builds a bounded command header/TFD in separate DMA ring/data slots, submits queue 0 with a producer-doorbell update, permits one outstanding command, retires it on an exact matching reply sequence, and fails closed after a bounded timeout. Per-command payload slots are 2 KiB to fit bounded UMAC scan requests; host vectors cover small commands, the maximum-sized payload, and TFD bounds.
- AX200 (Gen2 family 22000) follows Linux's unified-firmware flow: boot the runtime image, then send `INIT_EXTENDED_CFG_CMD`/`INIT_NVM`, read NVM sections 0–12 in validated 512-byte chunks, require software/regulatory sections, send the four-byte `NVM_ACCESS_COMPLETE` payload, configure PHY from firmware PHY-SKU and regular-runtime calibration TLVs, and wait for the PHY acknowledgement plus `INIT_COMPLETE_NOTIF`. Parser vectors cover the metadata, but firmware/NVM/PHY command behavior has not been run on AX200 hardware.
- Added bounded builders for Linux-referenced `SCAN_CFG_CMD` v5 and passive `SCAN_REQ_UMAC` v12 (2.4 GHz channels 1–13), gated on matching firmware command-version TLVs. `IwlAx200StartPassiveScan()` submits config then request through the serialized command path; `IwlAx200ServiceScan()` retires their responses and tracks UMAC scan completion. RX MPDU v1 notifications during scanning are length/CRC checked, parsed as Beacon/Probe Response frames, and kept in a bounded strongest-24 result list exposed through `DrvWifiGetScanResult()`. Host vectors cover synthetic RX descriptor offsets, CRC rejection, frame truncation, and BSS parsing.
- The network panel can start the driver's passive-scan callback through a scan-only `WIFI_STATION`, import its bounded results, and display up to six APs. This is not association: AX200 management-frame TX, EAPOL/data RX/TX, and hardware validation are absent. Firmware command, notification and RX descriptor assumptions remain unvalidated on hardware.
- Still confirm BAR layout, device revision, subsystem identity, power/reset, unified runtime boot and context-publication sequence on physical AX200 hardware; validate command/NVM/PHY/scan behavior before adding association.
- Host builds and fake/vector tests cannot establish hardware firmware boot or radio operation; test on physical AX200 hardware.

### 3. Radio configuration and management frames

- Read required NVM/OTP and regulatory/PHY information safely; use the device's MAC address.
- Handle RF-kill state and extend/validate the minimal host-command path for the firmware's NVM, PHY, scan, and association command/event sequence.
- Added a bounded Beacon/Probe Response parser for BSSID, SSID, privacy, and WPA2-PSK/CCMP RSN suite selection, plus 2.4/5 GHz channel-to-frequency conversion. `make test-wifi-scan` exercises valid beacons/probe responses and malformed/truncated IE rejection.
- A limited AX200 passive scan path now queues firmware config/request commands and consumes scan-complete/RX-MPDU notifications into a bounded driver result cache. Host vectors validate the payload builders; they do not emulate firmware notification sequencing or validate descriptor parsing on hardware. `DrvWifiImportScanResults()` transfers a completed driver cache into an active `WIFI_STATION` scan cache; the network panel now initializes a scan-only station coordinator, imports results, and displays up to six APs. Host vectors cover the cache/import behavior. Association callbacks are intentionally absent, so the station cannot connect yet.
- Added host-tested Open System Authentication Request and WPA2 Association Request builders, plus strict response parsers. `WIFI_STATION` can now drive AUTHENTICATING → ASSOCIATING through an optional management-frame TX callback and enters its existing WPA2 handshake after a successful association response. AX200 RX_MPDU v1 notifications are now decoded to bounded raw frames and synchronously forwarded to the bound station callback, so auth/association responses can reach that state machine. This is protocol/state-machine groundwork only; no AX200 management-frame TX path invokes it.
- Still validate unified firmware/NVM/PHY/scan behavior on hardware, implement AX200 management/data TX/RX callbacks, and connect to an open AP before encrypted networks.

### 4. WPA2-Personal/CCMP supplicant

- Use the current tested PBKDF2-HMAC-SHA1 PMK, PTK PRF, and EAPOL MIC helpers.
- Implemented a bounded WPA2-PSK EAPOL M1–M4 supplicant for descriptor version 2/CCMP-128 in `src/net/wpa2.c`: M1 replay/ANonce checks, PMK/PTK derivation, M2/M4 response generation, M3 MIC and replay validation, AES key unwrap, and GTK KDE extraction. It supports a fail-closed SNonce generator using the kernel mbedTLS entropy hook (CPU RDRAND in this build) as well as explicit test injection. The caller must validate the source BSSID and install returned keys into the radio.
- Implemented software CCMP-128 data-frame encryption/authentication/decryption and a 64-packet replay window. `make test-wpa2` exercises PMK/PTK/MIC known-answer vectors, synthetic M1–M4 + GTK unwrap, CCMP round-trip, bad-tag rejection/key clearing, and replay/reorder behavior.
- Still required before this can join a real AP: connect the supplicant and per-TID replay state to an actual radio TX/RX path; implement timeouts/retries and radio key installation; verify against packet captures and hardware. Host synthetic vectors do not prove AP interoperability. WPA3/SAE is a separate project.

### 5. Connect Wi-Fi to lwIP

- Added `src/net/wifi_netif.c` for RFC1042 802.11/Ethernet conversion and `src/net/wifi_lwip.c` for a WPA2-protected lwIP netif callback boundary: TX maps lwIP Ethernet frames to To-DS/CCMP, RX authenticates CCMP, applies per-key/per-TID replay windows, maps From-DS SNAP frames to Ethernet, and feeds lwIP.
- Added `src/net/wifi_station.c` to join the existing BSS parser, WPA2 supplicant, CCMP netif, and DHCP: it caches bounded scan results, selects the strongest matching WPA2-PSK/CCMP BSS, keeps the passphrase in RAM only, verifies the EAPOL source BSSID, runs M1–M4, installs keys, and starts DHCP. `NetHasDhcpLease`/`NetGetIpv4` now follow lwIP's default netif, so HTTP can use a secured Wi-Fi route once the radio is up.
- `WIFI_STATION` now supports scan-only initialization; association can use either a high-level callback or the new management-frame TX callback, followed by EAPOL TX, protected data TX, and disconnect callbacks. The UI wires only AX200 scan; management/data frame transport, station connection controls, and hardware validation remain incomplete.

### 6. Credentials UI and end-to-end release gate

- Add SSID list, security indication, masked WPA2 password entry, cancel/retry, and RAM-only credentials; never log the password.
- Test correct/wrong passwords, open AP, 2.4/5 GHz, DHCP/DNS/router failures, disconnect/reconnect, and reboot behavior on the actual AX200 computer.
- Verify an HTTPS page through the existing certificate-validation path. Only then mark “Internet connected.”

## Current truthful status

Milestone 0 is complete. Milestone 1 has code and host-side structural tests, but its firmware-module path has not been exercised in a booted image. Milestone 2 now includes PCI BAR mapping, CSR/APM power-up, RF-kill detection, DMA-safe firmware staging, context/RX/command-ring construction, context publication, a CPU_INIT_RUN request, CSR polling, minimal firmware ALIVE RX parsing, RX-buffer recycling, a serialized host-command path, unified runtime/NVM/PHY init state machines, and a limited passive 2.4 GHz scan command/notification/result-cache path. Host tests and builds pass, but no AX200 hardware/runtime validation has been performed; firmware boot, NVM/PHY/scan behavior, station integration, association, WPA2 key handoff, and end-to-end networking remain unverified or missing. Milestones 3–6 remain unfinished. The AX200 does not currently provide Internet access in ObsinOS.
