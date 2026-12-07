CC      := gcc
LD      := ld
AS      := gcc
CFLAGS  := -std=c11 -ffreestanding -fno-stack-protector -fno-stack-check \
           -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
           -fno-lto -fno-pic -fno-pie -m64 -march=x86-64 -mno-80387 -mno-mmx \
           -mno-sse -mno-sse2 -mno-red-zone -mcmodel=kernel \
           -Wall -Wextra -O2 -DLV_CONF_INCLUDE_SIMPLE \
           -Isrc/include -Isrc/net/lwip -Ivendor/limine -Ivendor/lvgl -Ivendor/lvgl/src \
           -Ivendor/lwip/src -Ivendor/lwip/src/include -Ivendor/lwip/src/apps/altcp_tls \
           -Ivendor/mbedtls/include -DMBEDTLS_CONFIG_FILE=\"obsinos_mbedtls_config.h\" -MMD -MP
LDFLAGS := -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -T linker.ld

KERNEL_C := $(shell find src -name '*.c')
KERNEL_S := $(shell find src -name '*.S')
LVGL_C   := $(shell find vendor/lvgl/src -name '*.c')
LWIP_C   := $(shell find vendor/lwip/src/core vendor/lwip/src/core/ipv4 -maxdepth 1 -name '*.c' 2>/dev/null) \
            $(shell find vendor/lwip/src/netif -maxdepth 1 -name 'ethernet.c' 2>/dev/null) \
            $(shell find vendor/lwip/src/apps/altcp_tls -maxdepth 1 -name 'altcp_tls_mbedtls*.c' 2>/dev/null)
MBEDTLS_C := $(shell find vendor/mbedtls/library -maxdepth 1 -name '*.c' 2>/dev/null)

KERNEL_OBJS := $(patsubst src/%.c,build/kernel/%.o,$(KERNEL_C)) \
               $(patsubst src/%.S,build/kernel/%.o,$(KERNEL_S))
LVGL_OBJS   := $(patsubst vendor/lvgl/src/%.c,build/lvgl/%.o,$(LVGL_C))
LWIP_OBJS   := $(patsubst vendor/lwip/src/%.c,build/lwip/%.o,$(LWIP_C))
MBEDTLS_OBJS := $(patsubst vendor/mbedtls/library/%.c,build/mbedtls/%.o,$(MBEDTLS_C))

-include $(KERNEL_OBJS:.o=.d) $(LVGL_OBJS:.o=.d) $(LWIP_OBJS:.o=.d) $(MBEDTLS_OBJS:.o=.d)

TARGET_ELF := build/obsinos.elf
WALLPAPER_WIDTH := 640
WALLPAPER_HEIGHT := 360
WALLPAPER_RAW := build/obsinos-wallpaper.bgra
SNAKE_ICON_NAMES := up right down left restart back
SNAKE_ICON_RAW := $(addprefix build/snake-icon-,$(addsuffix .bgra,$(SNAKE_ICON_NAMES)))
TARGET_ISO := obsinos.iso
TARGET_IMG := obsinos.img
AX200_FIRMWARE ?= # Optional linux-firmware iwlwifi-cc-a0-77.ucode path
IMG_SIZE_MIB := 64
IMG_PART_START := 2048
IMG_PART_SECTORS := $(shell echo $$(( ($(IMG_SIZE_MIB) - 2) * 2048 )))
IMG_PART_END := $(shell echo $$(( $(IMG_PART_START) + $(IMG_PART_SECTORS) - 1 )))
IMG_PART_OFFSET := $(shell echo $$(( $(IMG_PART_START) * 512 )))

.PHONY: all deps linux-iwlwifi-ref elf iso iso-nettest hdd run qemu-internet-test test test-http-url test-http-response test-wpa2 test-iwl-fw test-iwl-ctx-map test-iwl-hcmd test-iwl-scan-cmd test-iwl-tx test-wifi-scan test-wifi-station-scan test-wifi-mgmt test-wifi-link test-dma-pmm test-c-subset test-wifi clean

all: elf

# Sparse upstream Linux checkout for driver/firmware protocol reference only.
# The Linux driver is not directly linkable into this freestanding kernel.
linux-iwlwifi-ref:
	@if [ ! -d build/linux-iwlwifi/.git ]; then \
		mkdir -p build; \
		git clone --depth=1 --filter=blob:none --sparse https://github.com/torvalds/linux.git build/linux-iwlwifi; \
	fi
	git -C build/linux-iwlwifi sparse-checkout set \
		drivers/net/wireless/intel/iwlwifi \
		drivers/net/wireless/cfg80211 net/mac80211 net/wireless \
		include/linux include/net include/uapi/linux
	@echo "[REF] Linux iwlwifi source is available under build/linux-iwlwifi; it is reference code, not part of the ObsinOS build."

deps:
	@if [ ! -d vendor/limine ]; then \
		git clone --depth=1 --branch=v8.x-binary https://github.com/limine-bootloader/limine.git vendor/limine; \
	fi
	@if [ ! -d vendor/lvgl ]; then \
		git clone --depth=1 --branch=release/v8.3 https://github.com/lvgl/lvgl.git vendor/lvgl; \
	fi
	@if [ ! -d vendor/lwip/src ]; then \
		git clone --depth=1 --branch=STABLE-2_2_0_RELEASE https://github.com/lwip-tcpip/lwip.git vendor/lwip; \
	fi
	@if [ ! -d vendor/mbedtls/library ]; then \
		git clone --depth=1 --branch=v2.28.9 https://github.com/Mbed-TLS/mbedtls.git vendor/mbedtls; \
		git -C vendor/mbedtls checkout --detach 5e146adef63b326b04282252639bebc2730939c6; \
	fi

elf: $(TARGET_ELF)

vendor/limine/limine: vendor/limine/limine.c
	$(MAKE) -C vendor/limine limine

$(TARGET_ELF): $(KERNEL_OBJS) $(LVGL_OBJS) $(LWIP_OBJS) $(MBEDTLS_OBJS)
	@mkdir -p $(dir $@)
	$(LD) $(LDFLAGS) $(KERNEL_OBJS) $(LVGL_OBJS) $(LWIP_OBJS) $(MBEDTLS_OBJS) -o $@
	@echo "[LD] Built $(TARGET_ELF)"

build/kernel/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/kernel/%.o: src/%.S
	@mkdir -p $(dir $@)
	$(AS) -c $< -o $@

$(WALLPAPER_RAW): assets/obsinos-wallpaper.png tools/png_to_bgra.py Makefile
	@mkdir -p $(dir $@)
	python3 tools/png_to_bgra.py $< $@ $(WALLPAPER_WIDTH) $(WALLPAPER_HEIGHT)

build/snake-icon-%.bgra: assets/snake/%.png tools/png_to_bgra.py
	@mkdir -p $(dir $@)
	python3 tools/png_to_bgra.py $< $@ 48 48

build/kernel/gui/wallpaper.o: $(WALLPAPER_RAW)
build/kernel/gui/snake_icons.o: $(SNAKE_ICON_RAW)

build/lvgl/%.o: vendor/lvgl/src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wno-unused-parameter -Wno-sign-compare -c $< -o $@

build/lwip/%.o: vendor/lwip/src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wno-unused-parameter -Wno-sign-compare -c $< -o $@

build/mbedtls/%.o: vendor/mbedtls/library/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wno-unused-parameter -Wno-sign-compare -c $< -o $@

iso: $(TARGET_ELF) vendor/limine/limine
	@mkdir -p iso_root/boot/limine iso_root/EFI/BOOT
	cp $(TARGET_ELF) iso_root/boot/obsinos.elf
	cp boot/limine.conf iso_root/boot/limine/limine.conf
	@if [ -n "$(AX200_FIRMWARE)" ]; then \
		test -f "$(AX200_FIRMWARE)" || { echo "AX200_FIRMWARE file not found: $(AX200_FIRMWARE)"; exit 1; }; \
		cp "$(AX200_FIRMWARE)" iso_root/boot/iwlwifi-cc-a0-77.ucode; \
		printf '    module_path: boot():/boot/iwlwifi-cc-a0-77.ucode\n' >> iso_root/boot/limine/limine.conf; \
	else \
		rm -f iso_root/boot/iwlwifi-cc-a0-77.ucode; \
	fi
	@if [ "$(NETTEST)" = "1" ]; then \
		printf 'QEMU-only opt-in Internet self-test marker.\n' > build/obsinos-nettest.flag; \
		cp build/obsinos-nettest.flag iso_root/boot/; \
		printf '    module_path: boot():/boot/obsinos-nettest.flag obsinos-nettest\n' >> iso_root/boot/limine/limine.conf; \
	else \
		rm -f iso_root/boot/obsinos-nettest.flag; \
	fi
	cp vendor/limine/limine-bios.sys iso_root/boot/limine/
	cp vendor/limine/limine-bios-cd.bin iso_root/boot/limine/
	cp vendor/limine/limine-uefi-cd.bin iso_root/boot/limine/
	cp vendor/limine/BOOTX64.EFI iso_root/EFI/BOOT/
	xorriso -as mkisofs -b boot/limine/limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table \
		--efi-boot boot/limine/limine-uefi-cd.bin \
		-efi-boot-part --efi-boot-image --protective-msdos-label \
		iso_root -o $(TARGET_ISO)
	vendor/limine/limine bios-install $(TARGET_ISO)
	@echo "[ISO] Built bootable $(TARGET_ISO)"

# Opt-in image for the end-to-end QEMU Internet smoke test; never included in normal images.
iso-nettest: NETTEST := 1
iso-nettest: TARGET_ISO := obsinos-nettest.iso
iso-nettest: iso

# User-mode NAT provides the guest e1000 with DHCP and uses the host's active connection.
run: iso
	qemu-system-x86_64 -cdrom $(TARGET_ISO) -m 512M -nic user,model=e1000 -serial stdio

# Builds a special opt-in image, then verifies DHCP + DNS + validated HTTPS in QEMU.
qemu-internet-test: iso-nettest
	tools/qemu_internet_smoke.sh obsinos-nettest.iso

# Host-side known-answer tests for the WPA2 cryptographic helpers (not a radio test).
test-wpa2: $(TARGET_ELF) tests/wpa2_vectors.c
	$(CC) -std=c11 -O2 -no-pie -Isrc/include -Ivendor/mbedtls/include \
		-DMBEDTLS_CONFIG_FILE=\"obsinos_mbedtls_config.h\" \
		-I src/include tests/wpa2_vectors.c build/kernel/net/wpa2.o \
		$(MBEDTLS_OBJS) -o build/test-wpa2
	build/test-wpa2

test-iwl-fw: $(TARGET_ELF) tests/iwl_fw_vectors.c
	$(CC) -std=c11 -O2 -Isrc/include tests/iwl_fw_vectors.c \
		src/drivers/iwl_fw.c -o build/test-iwl-fw
	build/test-iwl-fw

test-iwl-ctx-map: tests/iwl_ctx_map_vectors.c src/drivers/iwl_ax200.c src/net/iwl_umac_scan.c src/net/iwl_tx.c src/net/wifi_scan.c
	$(CC) -std=c11 -O2 -Isrc/include -Isrc/net -Ivendor/limine tests/iwl_ctx_map_vectors.c \
		src/drivers/iwl_ax200.c src/net/iwl_hcmd.c src/net/iwl_tx.c \
		src/net/iwl_umac_scan.c src/net/wifi_scan.c -o build/test-iwl-ctx-map
	build/test-iwl-ctx-map

test-iwl-hcmd: tests/iwl_hcmd_vectors.c src/net/iwl_hcmd.c src/net/iwl_hcmd.h src/net/iwl_gen2.h
	@mkdir -p build
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc/include \
		tests/iwl_hcmd_vectors.c src/net/iwl_hcmd.c -o build/test-iwl-hcmd
	build/test-iwl-hcmd

test-iwl-scan-cmd: tests/iwl_scan_cmd_vectors.c src/net/iwl_umac_scan.c src/net/iwl_umac_scan.h src/net/wifi_scan.c
	@mkdir -p build
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc/include -Isrc/net \
		tests/iwl_scan_cmd_vectors.c src/net/iwl_umac_scan.c \
		src/net/wifi_scan.c -o build/test-iwl-scan-cmd
	build/test-iwl-scan-cmd

test-iwl-tx: tests/iwl_tx_vectors.c src/net/iwl_tx.c src/net/iwl_tx.h src/include/wifi_mgmt.h
	@mkdir -p build
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc/include -Isrc/net \
		tests/iwl_tx_vectors.c src/net/iwl_tx.c src/net/wifi_mgmt.c \
		-o build/test-iwl-tx
	build/test-iwl-tx

test-wifi-scan: tests/wifi_scan_vectors.c src/net/wifi_scan.c
	$(CC) -std=c11 -O2 -Isrc/include tests/wifi_scan_vectors.c \
		src/net/wifi_scan.c -o build/test-wifi-scan
	build/test-wifi-scan

test-wifi-station-scan: tests/wifi_station_scan_vectors.c src/net/wifi_station.c src/net/wifi_station_scan.c src/net/wifi_scan.c
	@mkdir -p build
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
		-Isrc/include -Ivendor/lwip/src/include -Isrc/net/lwip \
		tests/wifi_station_scan_vectors.c src/net/wifi_station.c \
		src/net/wifi_station_scan.c src/net/wifi_scan.c \
		-Wl,--gc-sections -o build/test-wifi-station-scan
	build/test-wifi-station-scan

test-wifi-mgmt: tests/wifi_mgmt_vectors.c src/net/wifi_mgmt.c src/include/wifi_mgmt.h
	@mkdir -p build
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc/include \
		tests/wifi_mgmt_vectors.c src/net/wifi_mgmt.c \
		-o build/test-wifi-mgmt
	build/test-wifi-mgmt

test-wifi-link: tests/wifi_link_vectors.c src/net/wifi_netif.c
	$(CC) -std=c11 -O2 -Isrc/include tests/wifi_link_vectors.c \
		src/net/wifi_netif.c -o build/test-wifi-link
	build/test-wifi-link

test-dma-pmm: tests/pmm_dma_vectors.c src/mm/pmm.c
	$(CC) -std=c11 -O2 -Isrc/include -Ivendor/limine \
		tests/pmm_dma_vectors.c src/mm/pmm.c -o build/test-dma-pmm
	build/test-dma-pmm

test-c-subset: tests/c_subset_vectors.c src/gui/c_subset.c
	$(CC) -std=c11 -O2 -Isrc/include tests/c_subset_vectors.c \
		src/gui/c_subset.c -o build/test-c-subset
	build/test-c-subset

test-http-url: tests/http_url_vectors.c src/net/http_url.c src/net/http_url.h
	@mkdir -p build
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc/include \
		tests/http_url_vectors.c src/net/http_url.c -o build/test-http-url
	build/test-http-url

test-http-response: tests/http_response_vectors.c src/net/http_response.c src/net/http_response.h
	@mkdir -p build
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc/include \
		tests/http_response_vectors.c src/net/http_response.c -o build/test-http-response
	build/test-http-response

test-wifi: test-wpa2 test-iwl-fw test-iwl-ctx-map test-iwl-hcmd test-iwl-scan-cmd test-iwl-tx test-wifi-scan test-wifi-station-scan test-wifi-mgmt test-wifi-link test-dma-pmm

test: test-wifi test-c-subset test-http-url test-http-response

hdd: $(TARGET_IMG)

$(TARGET_IMG): $(TARGET_ELF) vendor/limine/limine
	rm -f $@
	dd if=/dev/zero of=$@ bs=1M count=$(IMG_SIZE_MIB) status=none
	sgdisk $@ -n 1:$(IMG_PART_START):$(IMG_PART_END) -t 1:ef00 -m 1
	vendor/limine/limine bios-install $@
	mformat -i $(TARGET_IMG)@@$(IMG_PART_OFFSET) -T $(IMG_PART_SECTORS) -h 64 -s 32 ::
	mmd -i $(TARGET_IMG)@@$(IMG_PART_OFFSET) ::/EFI ::/EFI/BOOT ::/boot ::/boot/limine
	mcopy -i $(TARGET_IMG)@@$(IMG_PART_OFFSET) $(TARGET_ELF) ::/boot/obsinos.elf
	@cp boot/limine.conf build/limine-hdd.conf
	@if [ -n "$(AX200_FIRMWARE)" ]; then \
		test -f "$(AX200_FIRMWARE)" || { echo "AX200_FIRMWARE file not found: $(AX200_FIRMWARE)"; exit 1; }; \
		mcopy -i $(TARGET_IMG)@@$(IMG_PART_OFFSET) "$(AX200_FIRMWARE)" ::/boot/iwlwifi-cc-a0-77.ucode; \
		printf '    module_path: boot():/boot/iwlwifi-cc-a0-77.ucode\n' >> build/limine-hdd.conf; \
	else \
		echo "[HDD] AX200 firmware omitted; set AX200_FIRMWARE=/path/to/iwlwifi-cc-a0-77.ucode to include it."; \
	fi
	mcopy -i $(TARGET_IMG)@@$(IMG_PART_OFFSET) build/limine-hdd.conf ::/boot/limine/limine.conf
	mcopy -i $(TARGET_IMG)@@$(IMG_PART_OFFSET) vendor/limine/limine-bios.sys ::/boot/limine/
	mcopy -i $(TARGET_IMG)@@$(IMG_PART_OFFSET) vendor/limine/BOOTX64.EFI ::/EFI/BOOT/
	@echo "[HDD] Built bootable $(TARGET_IMG)"

clean:
	rm -rf build iso_root $(TARGET_ISO) $(TARGET_IMG)
