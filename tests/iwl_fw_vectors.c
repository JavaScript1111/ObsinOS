#include "iwl_fw.h"
#include <stdio.h>
#include <string.h>

static void write_le32(uint8_t* p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static void make_valid_image(uint8_t image[216]) {
    memset(image, 0, 216);
    write_le32(image + 4, 0x0A4C5749U);
    write_le32(image + 72, 0x00004D01U); /* major 0, minor 0, API 77, serial 1 */
    write_le32(image + 76, 1234);
    write_le32(image + 88, 19); /* runtime section TLV */
    write_le32(image + 92, 8);
    write_le32(image + 96, 0x00100000U); /* device destination */
    image[100] = 0x11; image[101] = 0x22; image[102] = 0x33; image[103] = 0x44;
    write_le32(image + 104, 20); /* init section TLV */
    write_le32(image + 108, 8);
    write_le32(image + 112, 0x00200000U);
    image[116] = 0xaa; image[117] = 0xbb; image[118] = 0xcc; image[119] = 0xdd;
    write_le32(image + 120, 19); /* CPU1/CPU2 separator retained for FW layout */
    write_le32(image + 124, 4);
    write_le32(image + 128, IWL_FW_CPU1_CPU2_SEPARATOR);
    write_le32(image + 132, 20);
    write_le32(image + 136, 4);
    write_le32(image + 140, IWL_FW_PAGING_SEPARATOR);
    write_le32(image + 144, 23); /* PHY SKU */
    write_le32(image + 148, 4);
    write_le32(image + 152, 0x00330012U);
    write_le32(image + 156, 22); /* default INIT calibration controls */
    write_le32(image + 160, 12);
    write_le32(image + 164, 0); /* IWL_UCODE_REGULAR */
    write_le32(image + 168, 0x11223344U); /* flow trigger */
    write_le32(image + 172, 0x55667788U); /* event trigger */
    write_le32(image + 176, 48); /* command version table */
    write_le32(image + 180, 12);
    image[184] = 0x6A; image[185] = 1; image[186] = 3; image[187] = 3;
    image[188] = 0x0C; image[189] = 1; image[190] = 5; image[191] = 1;
    image[192] = 0x0D; image[193] = 1; image[194] = 12; image[195] = 1;
    write_le32(image + 196, 22); /* default INIT calibration controls */
    write_le32(image + 200, 12);
    write_le32(image + 204, 1); /* IWL_UCODE_INIT */
    write_le32(image + 208, 0xAABBCCDDU);
    write_le32(image + 212, 0x12345678U);
}

int main(void) {
    uint8_t image[216];
    IWL_FW_INFO info;
    make_valid_image(image);
    if (!IwlFirmwareValidateAx200(image, sizeof(image), &info) ||
        ((info.version >> 8) & 0xffU) != 77 || info.build != 1234 ||
        info.tlv_count != 8 || !info.runtime_image_present || !info.init_image_present ||
        !info.phy_sku_present || info.phy_config != 0x00330012U ||
        !info.runtime_calib_present ||
        info.runtime_calib_flow_trigger != 0x11223344U ||
        info.runtime_calib_event_trigger != 0x55667788U ||
        !info.init_calib_present ||
        info.init_calib_flow_trigger != 0xAABBCCDDU ||
        info.init_calib_event_trigger != 0x12345678U ||
        !info.phy_cmd_version_present || info.phy_cmd_version != 3 ||
        !info.scan_cfg_cmd_version_present || info.scan_cfg_cmd_version != 5 ||
        !info.scan_req_cmd_version_present || info.scan_req_cmd_version != 12 ||
        info.runtime_section_count != 2 || info.init_section_count != 2 ||
        info.runtime_sections[0].device_address != 0x00100000U ||
        info.runtime_sections[0].length != 4 || info.runtime_sections[0].data[0] != 0x11 ||
        info.runtime_sections[1].device_address != IWL_FW_CPU1_CPU2_SEPARATOR ||
        info.runtime_sections[1].length != 0 ||
        info.init_sections[0].device_address != 0x00200000U ||
        info.init_sections[0].length != 4 || info.init_sections[0].data[3] != 0xdd ||
        info.init_sections[1].device_address != IWL_FW_PAGING_SEPARATOR ||
        info.init_sections[1].length != 0) {
        fprintf(stderr, "AX200 valid firmware container rejected\n");
        return 1;
    }

    image[4] ^= 1;
    if (IwlFirmwareValidateAx200(image, sizeof(image), &info)) {
        fprintf(stderr, "AX200 accepted invalid firmware magic\n");
        return 1;
    }
    make_valid_image(image);
    write_le32(image + 72, 0x00004C01U); /* unsupported API 76 */
    if (IwlFirmwareValidateAx200(image, sizeof(image), &info)) {
        fprintf(stderr, "AX200 accepted unsupported firmware API\n");
        return 1;
    }
    make_valid_image(image);
    write_le32(image + 92, 0xFFFFFFFFU); /* overrun first TLV */
    if (IwlFirmwareValidateAx200(image, sizeof(image), &info)) {
        fprintf(stderr, "AX200 accepted overflowing TLV length\n");
        return 1;
    }
    make_valid_image(image);
    write_le32(image + 104, 99); /* missing init image */
    if (IwlFirmwareValidateAx200(image, sizeof(image), &info)) {
        fprintf(stderr, "AX200 accepted firmware without init image\n");
        return 1;
    }
    make_valid_image(image);
    if (IwlFirmwareValidateAx200(image, sizeof(image) - 1, &info)) {
        fprintf(stderr, "AX200 accepted truncated firmware\n");
        return 1;
    }

    puts("AX200 firmware container tests passed");
    return 0;
}
