/**
  ******************************************************************************
  * @file    cmis_regmap.c
  * @brief   CMIS 5.4 ELSFP Register Map & Continuous Shadow Window Implementation
  ******************************************************************************
  */
#include "cmis_regmap.h"
#include <stdio.h>
#include <string.h>

/* Page memory persistent allocations (128 bytes each) */
static uint8_t s_lower_page[128];
static uint8_t s_page_00_info[128];
static uint8_t s_page_01_caps[128];
static uint8_t s_page_02_ctrl[128];
static uint8_t s_page_10_lane[128];
static uint8_t s_page_9f_cdb[128];

/* Active 256-Byte Continuous Shadow Window for GPDMA (32-bit aligned) */
__attribute__((aligned(4))) static uint8_t s_active_shadow_window[CMIS_SHADOW_WINDOW_SIZE];

static uint8_t s_active_upper_page = CMIS_PAGE_00_INFO;

/******************************************************************************
* Function : get_page_storage
* Arthur: Venom
* Purpose: Internal helper to resolve storage pointer for requested CMIS page
* parameter: uint8_t page -> uint8_t *
* memo: None
**********************************************************************************/
static uint8_t *get_page_storage(uint8_t page) {
    switch (page) {
        case CMIS_PAGE_00_INFO:     return s_page_00_info;
        case CMIS_PAGE_01_CAPS:     return s_page_01_caps;
        case CMIS_PAGE_02_CTRL:     return s_page_02_ctrl;
        case CMIS_PAGE_10_LANE_MON: return s_page_10_lane;
        case CMIS_PAGE_9F_CDB:      return s_page_9f_cdb;
        default:                    return s_page_00_info;
    }
}

/******************************************************************************
* Function : cmis_regmap_init
* Arthur: Venom
* Purpose: Initialize all CMIS register pages and build initial 256B Shadow Window
* parameter: void -> void
* memo: None
**********************************************************************************/
void cmis_regmap_init(void) {
    memset(s_lower_page, 0, sizeof(s_lower_page));
    memset(s_page_00_info, 0, sizeof(s_page_00_info));
    memset(s_page_01_caps, 0, sizeof(s_page_01_caps));
    memset(s_page_02_ctrl, 0, sizeof(s_page_02_ctrl));
    memset(s_page_10_lane, 0, sizeof(s_page_10_lane));
    memset(s_page_9f_cdb, 0, sizeof(s_page_9f_cdb));
    memset(s_active_shadow_window, 0, sizeof(s_active_shadow_window));

    /* ---------------- Lower Page Default Setup ---------------- */
    s_lower_page[CMIS_REG_IDENTIFIER]        = 0x1E; /* 0x1E = ELSFP Form Factor */
    s_lower_page[CMIS_REG_REVISION]          = 0x54; /* 0x54 = CMIS 5.4 Compliance */
    s_lower_page[CMIS_REG_FLAT_MEM]          = 0x00; /* Paged Memory supported */
    s_lower_page[CMIS_REG_MODULE_STATE]      = CMIS_MODULE_STATE_LOW_PWR;
    s_lower_page[CMIS_REG_BANK_SELECT]       = 0x00;
    s_lower_page[CMIS_REG_PAGE_SELECT]       = CMIS_PAGE_00_INFO;

    /* Initialize Default Telemetry: 25.0 C, 3.3V */
    s_lower_page[CMIS_REG_TEMP_MSB]          = 0x19; /* 25 C */
    s_lower_page[CMIS_REG_TEMP_LSB]          = 0x00;
    s_lower_page[CMIS_REG_VCC_MSB]           = 0x80; /* 33000 = 0x80E8 (3.3V) */
    s_lower_page[CMIS_REG_VCC_LSB]           = 0xE8;
    s_lower_page[CMIS_REG_LASER_ACTIVE_MASK] = 0x00; /* Lasers off initially */

    /* Scratchpad test registers in Lower Page (0x20..0x2F) */
    for (int i = 0x20; i < 0x30; i++) {
        s_lower_page[i] = (uint8_t)i;
    }

    /* ---------------- Upper Page 00h (Vendor Info) Setup ---------------- */
    /* Vendor Name: 16 bytes "GIS-CPO         " */
    memcpy(&s_page_00_info[0x80 - 0x80], "GIS-CPO         ", 16);
    /* Vendor OUI: 3 bytes 0x00, 0x1A, 0x11 */
    s_page_00_info[0x90 - 0x80] = 0x00;
    s_page_00_info[0x91 - 0x80] = 0x1A;
    s_page_00_info[0x92 - 0x80] = 0x11;
    /* Part Number: 16 bytes "ELSFP-CW-8CH    " */
    memcpy(&s_page_00_info[0x93 - 0x80], "ELSFP-CW-8CH    ", 16);
    /* Revision: 2 bytes "10" */
    memcpy(&s_page_00_info[0xA3 - 0x80], "10", 2);
    /* Serial Number: 16 bytes "GIS202611020001 " */
    memcpy(&s_page_00_info[0xA5 - 0x80], "GIS202611020001 ", 16);
    /* Date Code: 8 bytes "20261102" */
    memcpy(&s_page_00_info[0xB5 - 0x80], "20261102", 8);

    /* ---------------- Upper Page 01h (Capabilities) Setup ---------------- */
    s_page_01_caps[0x80 - 0x80] = 0x08; /* Max Power Class 8 */
    s_page_01_caps[0x81 - 0x80] = 0x0C; /* 12.5 MHz I3C SDR supported */
    s_page_01_caps[0x82 - 0x80] = 0x03; /* CDB Supported + EPL Supported */
    s_page_01_caps[0x83 - 0x80] = 0x08; /* 8 Optical CW Laser Channels */

    /* ---------------- Upper Page 02h (Module Control) Setup ---------------- */
    s_page_02_ctrl[CMIS_REG_LOWPWR_OVERRIDE - 0x80] = 0x00;
    s_page_02_ctrl[CMIS_REG_SOFT_RESET - 0x80]      = 0x00;
    /* Default: all 8 optical channels disabled until Host enables them */
    s_page_02_ctrl[CMIS_REG_TXDIS_MASK - 0x80]      = 0xFF;

    /* Build Initial Continuous Shadow Window */
    memcpy(&s_active_shadow_window[0], s_lower_page, 128);
    memcpy(&s_active_shadow_window[128], s_page_00_info, 128);
    s_active_upper_page = CMIS_PAGE_00_INFO;
}

/******************************************************************************
* Function : cmis_regmap_get_shadow_window
* Arthur: Venom
* Purpose: Get pointer to continuous 256-Byte Active Shadow Window for GPDMA
* parameter: void -> uint8_t *
* memo: None
**********************************************************************************/
uint8_t *cmis_regmap_get_shadow_window(void) {
    return s_active_shadow_window;
}

/******************************************************************************
* Function : cmis_regmap_get_active_page
* Arthur: Venom
* Purpose: Get the currently active Upper Page index
* parameter: void -> uint8_t
* memo: None
**********************************************************************************/
uint8_t cmis_regmap_get_active_page(void) {
    return s_active_upper_page;
}

/******************************************************************************
* Function : cmis_regmap_set_active_page
* Arthur: Venom
* Purpose: Set active Upper Page index and refresh Upper 128B of Shadow Window
* parameter: uint8_t page -> void
* memo: None
**********************************************************************************/
void cmis_regmap_set_active_page(uint8_t page) {
    /* 1. Save currently active upper 128B back into persistent storage */
    uint8_t *cur_storage = get_page_storage(s_active_upper_page);
    memcpy(cur_storage, &s_active_shadow_window[128], 128);

    /* 2. Switch page */
    s_active_upper_page = page;
    s_active_shadow_window[CMIS_REG_PAGE_SELECT] = page;
    s_lower_page[CMIS_REG_PAGE_SELECT] = page;

    /* 3. Load newly selected page into upper 128B of shadow window */
    uint8_t *new_storage = get_page_storage(page);
    memcpy(&s_active_shadow_window[128], new_storage, 128);
}

/******************************************************************************
* Function : cmis_regmap_set_module_state
* Arthur: Venom
* Purpose: Set current module state in register map
* parameter: cmis_module_state_t state -> void
* memo: None
**********************************************************************************/
void cmis_regmap_set_module_state(cmis_module_state_t state) {
    s_lower_page[CMIS_REG_MODULE_STATE] = (uint8_t)state;
    s_active_shadow_window[CMIS_REG_MODULE_STATE] = (uint8_t)state;
}

/******************************************************************************
* Function : cmis_regmap_get_module_state
* Arthur: Venom
* Purpose: Get current module state from register map
* parameter: void -> cmis_module_state_t
* memo: None
**********************************************************************************/
cmis_module_state_t cmis_regmap_get_module_state(void) {
    return (cmis_module_state_t)s_active_shadow_window[CMIS_REG_MODULE_STATE];
}

/******************************************************************************
* Function : cmis_regmap_commit_write
* Arthur: Venom
* Purpose: Synchronize written bytes from Shadow Window back into CMIS page storage
* parameter: uint8_t reg_offset, uint16_t len -> void
* memo: None
**********************************************************************************/
void cmis_regmap_commit_write(uint8_t reg_offset, uint16_t len) {
    for (uint16_t i = 0; i < len; i++) {
        uint8_t reg = (reg_offset + i) & 0xFF;
        uint8_t val = s_active_shadow_window[reg];

        /* Update lower page persistent storage */
        if (reg < 128) {
            s_lower_page[reg] = val;
            /* Detect Page Select Register Write */
            if (reg == CMIS_REG_PAGE_SELECT) {
                cmis_regmap_set_active_page(val);
            }
        } else {
            /* Update currently active upper page persistent storage */
            uint8_t *storage = get_page_storage(s_active_upper_page);
            storage[reg - 128] = val;
        }
    }
}

/******************************************************************************
* Function : cmis_regmap_update_telemetry
* Arthur: Venom
* Purpose: Update telemetry data in Lower Page and Upper Page 10h
* parameter: float temp_c, float vcc_volts, const uint16_t opt_power_uW[8], const uint16_t ldd_current_mA[8] -> void
* memo: None
**********************************************************************************/
void cmis_regmap_update_telemetry(float temp_c, float vcc_volts,
                                  const uint16_t opt_power_uW[8],
                                  const uint16_t ldd_current_mA[8]) {
    int16_t temp_code = (int16_t)(temp_c * 256.0f);
    s_lower_page[CMIS_REG_TEMP_MSB] = (uint8_t)(temp_code >> 8);
    s_lower_page[CMIS_REG_TEMP_LSB] = (uint8_t)(temp_code & 0xFF);
    s_active_shadow_window[CMIS_REG_TEMP_MSB] = s_lower_page[CMIS_REG_TEMP_MSB];
    s_active_shadow_window[CMIS_REG_TEMP_LSB] = s_lower_page[CMIS_REG_TEMP_LSB];

    uint16_t vcc_code = (uint16_t)(vcc_volts * 10000.0f);
    s_lower_page[CMIS_REG_VCC_MSB] = (uint8_t)(vcc_code >> 8);
    s_lower_page[CMIS_REG_VCC_LSB] = (uint8_t)(vcc_code & 0xFF);
    s_active_shadow_window[CMIS_REG_VCC_MSB] = s_lower_page[CMIS_REG_VCC_MSB];
    s_active_shadow_window[CMIS_REG_VCC_LSB] = s_lower_page[CMIS_REG_VCC_LSB];

    /* Update Page 10h telemetry according to OIF-CMIS-05.4 Table 8-16 */
    if (opt_power_uW && ldd_current_mA) {
        /* Bytes 0x80..0x8F (Offset 0..15 in Page 10h): 8 Channels Tx Optical Power (0.1 uW LSB) */
        for (int ch = 0; ch < 8; ch++) {
            s_page_10_lane[ch * 2 + 0] = (uint8_t)(opt_power_uW[ch] >> 8);
            s_page_10_lane[ch * 2 + 1] = (uint8_t)(opt_power_uW[ch] & 0xFF);
        }
        /* Bytes 0x90..0x9F (Offset 16..31 in Page 10h): 8 Channels Tx Laser Bias Current (2 uA LSB) */
        for (int ch = 0; ch < 8; ch++) {
            s_page_10_lane[16 + ch * 2 + 0] = (uint8_t)(ldd_current_mA[ch] >> 8);
            s_page_10_lane[16 + ch * 2 + 1] = (uint8_t)(ldd_current_mA[ch] & 0xFF);
        }
        if (s_active_upper_page == CMIS_PAGE_10_LANE_MON) {
            memcpy(&s_active_shadow_window[128], s_page_10_lane, 128);
        }
    }
}

/******************************************************************************
* Function : cmis_regmap_set_interrupt
* Arthur: Venom
* Purpose: Set or clear a global interrupt flag in Lower Page Byte 8
* parameter: uint8_t flag, bool active -> void
* memo: None
**********************************************************************************/
void cmis_regmap_set_interrupt(uint8_t flag, bool active) {
    if (active) {
        s_lower_page[CMIS_REG_INT_FLAGS] |= flag;
    } else {
        s_lower_page[CMIS_REG_INT_FLAGS] &= ~flag;
    }
    s_active_shadow_window[CMIS_REG_INT_FLAGS] = s_lower_page[CMIS_REG_INT_FLAGS];
}

/******************************************************************************
* Function : cmis_regmap_dump_page
* Arthur: Venom
* Purpose: Dump the contents of a specified page for diagnostic console display
* parameter: uint16_t page_num -> void
* memo: None
**********************************************************************************/
void cmis_regmap_dump_page(uint16_t page_num) {
    const uint8_t *buf = NULL;
    const char *name = "Unknown";

    if (page_num == 0x00) {
        buf = s_lower_page;
        name = "Lower Page (00h)";
    } else if (page_num == 0x100) {
        buf = s_page_00_info;
        name = "Upper Page 00h (Vendor & Identification)";
    } else if (page_num == 0x101) {
        buf = s_page_01_caps;
        name = "Upper Page 01h (Advertised Capabilities)";
    } else if (page_num == 0x102) {
        buf = s_page_02_ctrl;
        name = "Upper Page 02h (Module Control)";
    } else if (page_num == 0x110) {
        buf = s_page_10_lane;
        name = "Upper Page 10h (Lane Telemetry)";
    } else if (page_num == 0x19F) {
        buf = s_page_9f_cdb;
        name = "Upper Page 9Fh (CDB / OTA)";
    } else if (page_num == 0xFFFF) {
        buf = s_active_shadow_window;
        name = "Active 256-Byte Shadow Window (GPDMA Linear View)";
        printf("\r\n=== CMIS Dump: %s ===\r\n", name);
        for (uint16_t r = 0; r < 256; r += 16) {
            printf("  [0x%02X] ", r);
            for (uint16_t c = 0; c < 16; c++) printf("%02X ", buf[r + c]);
            printf(" | ");
            for (uint16_t c = 0; c < 16; c++) {
                char ch = (char)buf[r + c];
                printf("%c", (ch >= 32 && ch <= 126) ? ch : '.');
            }
            printf("\r\n");
        }
        return;
    }

    if (!buf) return;
    printf("\r\n=== CMIS Dump: %s ===\r\n", name);
    for (uint16_t r = 0; r < 128; r += 16) {
        printf("  [0x%02X] ", (page_num == 0x00) ? r : (0x80 + r));
        for (uint16_t c = 0; c < 16; c++) printf("%02X ", buf[r + c]);
        printf(" | ");
        for (uint16_t c = 0; c < 16; c++) {
            char ch = (char)buf[r + c];
            printf("%c", (ch >= 32 && ch <= 126) ? ch : '.');
        }
        printf("\r\n");
    }
}

/******************************************************************************
* Function : cmis_regmap_set_laser_active_mask
* Arthur: Venom
* Purpose: Update 8-channel laser active status mask in Lower Page 0x1A
* parameter: uint8_t active_mask -> void
* memo: None
**********************************************************************************/
void cmis_regmap_set_laser_active_mask(uint8_t active_mask) {
    /* Synchronize both persistent lower page storage and linear shadow window */
    s_lower_page[CMIS_REG_LASER_ACTIVE_MASK] = active_mask;
    s_active_shadow_window[CMIS_REG_LASER_ACTIVE_MASK] = active_mask;
}

/******************************************************************************
* Function : cmis_regmap_get_laser_active_mask
* Arthur: Venom
* Purpose: Get 8-channel laser active status mask from Lower Page 0x1A
* parameter: void -> uint8_t
* memo: None
**********************************************************************************/
uint8_t cmis_regmap_get_laser_active_mask(void) {
    return s_lower_page[CMIS_REG_LASER_ACTIVE_MASK];
}

/******************************************************************************
* Function : cmis_regmap_get_txdis_mask
* Arthur: Venom
* Purpose: Read channel TxDisable mask from Upper Page 02h (0x82)
* parameter: void -> uint8_t
* memo: None
**********************************************************************************/
uint8_t cmis_regmap_get_txdis_mask(void) {
    return s_page_02_ctrl[CMIS_REG_TXDIS_MASK - 0x80];
}

/******************************************************************************
* Function : cmis_regmap_get_lowpwr_override
* Arthur: Venom
* Purpose: Read LowPwr Override request from Upper Page 02h (0x80)
* parameter: void -> uint8_t
* memo: None
**********************************************************************************/
uint8_t cmis_regmap_get_lowpwr_override(void) {
    return s_page_02_ctrl[CMIS_REG_LOWPWR_OVERRIDE - 0x80];
}

/******************************************************************************
* Function : cmis_regmap_get_lane_telemetry
* Arthur: Venom
* Purpose: Read 16-bit optical power and laser bias for specified lane from Page 10h
* parameter: uint8_t lane, uint16_t *pwr_0_1uW, uint16_t *bias_2uA -> bool
* memo: None
**********************************************************************************/
bool cmis_regmap_get_lane_telemetry(uint8_t lane, uint16_t *pwr_0_1uW, uint16_t *bias_2uA) {
    if (lane >= 8) return false;
    if (pwr_0_1uW) {
        *pwr_0_1uW = (uint16_t)((s_page_10_lane[lane * 2] << 8) | s_page_10_lane[lane * 2 + 1]);
    }
    if (bias_2uA) {
        *bias_2uA = (uint16_t)((s_page_10_lane[16 + lane * 2] << 8) | s_page_10_lane[16 + lane * 2 + 1]);
    }
    return true;
}

