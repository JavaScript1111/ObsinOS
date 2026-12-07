#ifndef OBSINOS_IWL_FW_H
#define OBSINOS_IWL_FW_H

#include "types.h"

#define IWL_FW_MAX_SECTIONS 64U
#define IWL_FW_CPU1_CPU2_SEPARATOR 0xFFFFCCCCU
#define IWL_FW_PAGING_SEPARATOR 0xAAAABBBBU

typedef struct {
    uint32_t tlv_type;
    uint32_t device_address;
    const uint8_t* data;
    size_t length;
} IWL_FW_SECTION;

typedef struct {
    uint32_t version;
    uint32_t build;
    uint32_t tlv_count;
    bool runtime_image_present;
    bool init_image_present;
    uint16_t runtime_section_count;
    uint16_t init_section_count;
    bool phy_sku_present;
    bool runtime_calib_present;
    bool init_calib_present;
    bool phy_cmd_version_present;
    uint32_t phy_config;
    uint32_t runtime_calib_flow_trigger;
    uint32_t runtime_calib_event_trigger;
    uint32_t init_calib_flow_trigger;
    uint32_t init_calib_event_trigger;
    uint8_t phy_cmd_version;
    bool scan_cfg_cmd_version_present;
    bool scan_req_cmd_version_present;
    uint8_t scan_cfg_cmd_version;
    uint8_t scan_req_cmd_version;
    IWL_FW_SECTION runtime_sections[IWL_FW_MAX_SECTIONS];
    IWL_FW_SECTION init_sections[IWL_FW_MAX_SECTIONS];
} IWL_FW_INFO;

/* Parse the Intel TLV container and expose bounded, zero-copy API-77 section
 * views. The input module must remain resident while the views are in use. */
bool IwlFirmwareParseAx200(const uint8_t* image, size_t image_size,
                           IWL_FW_INFO* info);

/* Compatibility validator; validates all TLVs and extracts section metadata,
 * but does not upload firmware or boot the adapter. */
bool IwlFirmwareValidateAx200(const uint8_t* image, size_t image_size,
                              IWL_FW_INFO* info);

#endif
