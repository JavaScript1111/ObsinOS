#include "../include/iwl_fw.h"

#define IWL_TLV_HEADER_SIZE 88U
#define IWL_TLV_MAGIC 0x0A4C5749U
#define IWL_AX200_UCODE_API 77U
#define IWL_UCODE_TLV_SEC_RT 19U
#define IWL_UCODE_TLV_SEC_INIT 20U
#define IWL_UCODE_TLV_SECURE_SEC_RT 24U
#define IWL_UCODE_TLV_SECURE_SEC_INIT 25U
#define IWL_UCODE_TLV_DEF_CALIB 22U
#define IWL_UCODE_TLV_PHY_SKU 23U
#define IWL_UCODE_TLV_CMD_VERSIONS 48U
#define IWL_UCODE_TYPE_REGULAR 0U
#define IWL_UCODE_TYPE_INIT 1U
#define IWL_CMD_PHY_CONFIGURATION 0x6AU
#define IWL_CMD_SCAN_CFG 0x0CU
#define IWL_CMD_SCAN_REQ_UMAC 0x0DU
#define IWL_CMD_GROUP_LONG 0x01U
#define IWL_TLV_MAX_COUNT 65536U

static uint32_t read_le32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool IwlFirmwareParseAx200(const uint8_t* image, size_t image_size,
                           IWL_FW_INFO* info) {
    if (!image || !info || image_size < IWL_TLV_HEADER_SIZE) return false;
    if (read_le32(image) != 0 || read_le32(image + 4) != IWL_TLV_MAGIC) return false;

    uint32_t version = read_le32(image + 72);
    /* Intel encodes firmware as major/minor/API/serial, API in bits 8..15. */
    if (((version >> 8) & 0xffU) != IWL_AX200_UCODE_API) return false;

    IWL_FW_INFO parsed = {0};
    parsed.version = version;
    parsed.build = read_le32(image + 76);

    size_t offset = IWL_TLV_HEADER_SIZE;
    while (offset < image_size) {
        if (image_size - offset < 8 || parsed.tlv_count >= IWL_TLV_MAX_COUNT)
            return false;
        uint32_t type = read_le32(image + offset);
        uint32_t length = read_le32(image + offset + 4);
        size_t available = image_size - offset - 8;
        uint64_t padded_length = ((uint64_t)length + 3U) & ~3ULL;
        if (padded_length > available) return false;

        const uint8_t* tlv_data = image + offset + 8U;
        if (type == IWL_UCODE_TLV_PHY_SKU) {
            if (length != 4U) return false;
            parsed.phy_config = read_le32(tlv_data);
            parsed.phy_sku_present = true;
        } else if (type == IWL_UCODE_TLV_DEF_CALIB) {
            if (length != 12U) return false;
            uint32_t ucode_type = read_le32(tlv_data);
            if (ucode_type == IWL_UCODE_TYPE_REGULAR) {
                parsed.runtime_calib_flow_trigger = read_le32(tlv_data + 4U);
                parsed.runtime_calib_event_trigger = read_le32(tlv_data + 8U);
                parsed.runtime_calib_present = true;
            } else if (ucode_type == IWL_UCODE_TYPE_INIT) {
                parsed.init_calib_flow_trigger = read_le32(tlv_data + 4U);
                parsed.init_calib_event_trigger = read_le32(tlv_data + 8U);
                parsed.init_calib_present = true;
            }
        } else if (type == IWL_UCODE_TLV_CMD_VERSIONS) {
            if ((length % 4U) != 0) return false;
            for (uint32_t i = 0; i < length; i += 4U) {
                if (tlv_data[i + 1U] != IWL_CMD_GROUP_LONG) continue;
                if (tlv_data[i] == IWL_CMD_PHY_CONFIGURATION) {
                    parsed.phy_cmd_version = tlv_data[i + 2U];
                    parsed.phy_cmd_version_present = true;
                } else if (tlv_data[i] == IWL_CMD_SCAN_CFG) {
                    parsed.scan_cfg_cmd_version = tlv_data[i + 2U];
                    parsed.scan_cfg_cmd_version_present = true;
                } else if (tlv_data[i] == IWL_CMD_SCAN_REQ_UMAC) {
                    parsed.scan_req_cmd_version = tlv_data[i + 2U];
                    parsed.scan_req_cmd_version_present = true;
                }
            }
        }

        if (type == IWL_UCODE_TLV_SEC_RT ||
            type == IWL_UCODE_TLV_SECURE_SEC_RT) {
            if (length < 4 || parsed.runtime_section_count >= IWL_FW_MAX_SECTIONS)
                return false;
            uint32_t destination = read_le32(image + offset + 8);
            bool separator = destination == IWL_FW_CPU1_CPU2_SEPARATOR ||
                             destination == IWL_FW_PAGING_SEPARATOR;
            if ((!separator && length == 4) || (separator && length != 4))
                return false;
            IWL_FW_SECTION* section =
                &parsed.runtime_sections[parsed.runtime_section_count++];
            section->tlv_type = type;
            section->device_address = destination;
            section->data = image + offset + 12;
            section->length = length - 4U;
            if (!separator) parsed.runtime_image_present = true;
        }
        if (type == IWL_UCODE_TLV_SEC_INIT ||
            type == IWL_UCODE_TLV_SECURE_SEC_INIT) {
            if (length < 4 || parsed.init_section_count >= IWL_FW_MAX_SECTIONS)
                return false;
            uint32_t destination = read_le32(image + offset + 8);
            bool separator = destination == IWL_FW_CPU1_CPU2_SEPARATOR ||
                             destination == IWL_FW_PAGING_SEPARATOR;
            if ((!separator && length == 4) || (separator && length != 4))
                return false;
            IWL_FW_SECTION* section =
                &parsed.init_sections[parsed.init_section_count++];
            section->tlv_type = type;
            section->device_address = destination;
            section->data = image + offset + 12;
            section->length = length - 4U;
            if (!separator) parsed.init_image_present = true;
        }
        parsed.tlv_count++;
        offset += 8 + (size_t)padded_length;
    }

    if (offset != image_size || parsed.tlv_count == 0 ||
        !parsed.runtime_image_present || !parsed.init_image_present) return false;
    *info = parsed;
    return true;
}

bool IwlFirmwareValidateAx200(const uint8_t* image, size_t image_size,
                              IWL_FW_INFO* info) {
    return IwlFirmwareParseAx200(image, image_size, info);
}
