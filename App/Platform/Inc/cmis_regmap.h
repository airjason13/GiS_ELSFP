/**
  ******************************************************************************
  * @file    cmis_regmap.h
  * @brief   CMIS 5.4 ELSFP Register Map & Continuous Shadow Window
  *          OIF-CMIS-05.4 Specification Compliant
  ******************************************************************************
  */
#ifndef CMIS_REGMAP_H
#define CMIS_REGMAP_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Paged Memory Structure Definitions */
#define CMIS_PAGE_SIZE               128
#define CMIS_SHADOW_WINDOW_SIZE      256

#define CMIS_LOWER_PAGE_START        0x00
#define CMIS_UPPER_PAGE_START        0x80

/* Supported Upper Pages */
#define CMIS_PAGE_00_INFO            0x00  /* Vendor Info & Identification */
#define CMIS_PAGE_01_CAPS            0x01  /* Advertised Capabilities */
#define CMIS_PAGE_02_CTRL            0x02  /* Module Controls & Channel TxDis */
#define CMIS_PAGE_10_LANE_MON        0x10  /* 8-Channel Optical & LDD Telemetry */
#define CMIS_PAGE_9F_CDB             0x9F  /* Command Descriptor Block (OTA/Firmware) */

/* CMIS Module State (Lower Page 00h, Byte 3) */
typedef enum {
    CMIS_MODULE_STATE_LOW_PWR        = 0x01,
    CMIS_MODULE_STATE_PWR_UP         = 0x02,
    CMIS_MODULE_STATE_READY          = 0x03,
    CMIS_MODULE_STATE_PWR_DN         = 0x04,
    CMIS_MODULE_STATE_FAULT          = 0x05
} cmis_module_state_t;

/* Global Interrupt Flags (Lower Page 00h, Byte 8) */
#define CMIS_INT_FLAG_CDB_COMPLETED  (1 << 0)
#define CMIS_INT_FLAG_MODULE_FAULT   (1 << 1)
#define CMIS_INT_FLAG_TEMP_ALARM     (1 << 2)
#define CMIS_INT_FLAG_VCC_ALARM      (1 << 3)
#define CMIS_INT_FLAG_INTERLOCK_TRIP (1 << 4)

/* Lower Page Register Offsets */
#define CMIS_REG_IDENTIFIER          0x00  /* 0x1E = ELSFP */
#define CMIS_REG_REVISION            0x01  /* 0x54 = CMIS 5.4 */
#define CMIS_REG_FLAT_MEM            0x02  /* 0x00 = Paging supported */
#define CMIS_REG_MODULE_STATE        0x03  /* Current Module State */
#define CMIS_REG_INT_FLAGS           0x08  /* Latched Global Interrupt Flags */
#define CMIS_REG_TEMP_MSB            0x0E  /* Module Temperature MSB */
#define CMIS_REG_TEMP_LSB            0x0F  /* Module Temperature LSB */
#define CMIS_REG_VCC_MSB             0x10  /* Supply Voltage MSB */
#define CMIS_REG_VCC_LSB             0x11  /* Supply Voltage LSB */
#define CMIS_REG_LASER_ACTIVE_MASK   0x1A  /* 8-Channel Laser Output Status */
#define CMIS_REG_BANK_SELECT         0x7E  /* Bank Select (0x00) */
#define CMIS_REG_PAGE_SELECT         0x7F  /* Page Select Register */

/* Upper Page 02h (Module Control) Offsets */
#define CMIS_REG_LOWPWR_OVERRIDE     0x80  /* 0x00 = LowPwr, 0x01 = Request HighPwr */
#define CMIS_REG_SOFT_RESET          0x81  /* Write 0x01 = Software Reset */
#define CMIS_REG_TXDIS_MASK          0x82  /* Bitmask: 1 = Disable channel */

/* Upper Page 10h (Lane Telemetry) Offsets - OIF-CMIS-05.4 Table 8-16 */
#define CMIS_REG_PAGE10_OPT_PWR_BASE 0x80  /* 8 channels, 2 bytes each (0.1 uW LSB) */
#define CMIS_REG_PAGE10_BIAS_BASE    0x90  /* 8 channels, 2 bytes each (2 uA LSB) */

/* Upper Page 9Fh (CDB) Offsets */
#define CMIS_REG_CDB_CMD_MSB         0x80
#define CMIS_REG_CDB_CMD_LSB         0x81
#define CMIS_REG_CDB_STATUS          0x82  /* 0x01: Success, 0x02: Busy, 0x03: Fail */
#define CMIS_REG_CDB_ERRCODE         0x83

/******************************************************************************
* Function : cmis_regmap_init
* Arthur: Venom
* Purpose: Initialize all CMIS register pages and build initial 256B Shadow Window
* parameter: void -> void
* memo: None
**********************************************************************************/
void cmis_regmap_init(void);

/******************************************************************************
* Function : cmis_regmap_get_shadow_window
* Arthur: Venom
* Purpose: Get pointer to continuous 256-Byte Active Shadow Window for GPDMA
* parameter: void -> uint8_t *
* memo: None
**********************************************************************************/
uint8_t *cmis_regmap_get_shadow_window(void);

/******************************************************************************
* Function : cmis_regmap_get_active_page
* Arthur: Venom
* Purpose: Get the currently active Upper Page index
* parameter: void -> uint8_t
* memo: None
**********************************************************************************/
uint8_t cmis_regmap_get_active_page(void);

/******************************************************************************
* Function : cmis_regmap_set_active_page
* Arthur: Venom
* Purpose: Set active Upper Page index and refresh Upper 128B of Shadow Window
* parameter: uint8_t page -> void
* memo: None
**********************************************************************************/
void cmis_regmap_set_active_page(uint8_t page);

/******************************************************************************
* Function : cmis_regmap_set_module_state
* Arthur: Venom
* Purpose: Set current module state in register map
* parameter: cmis_module_state_t state -> void
* memo: None
**********************************************************************************/
void cmis_regmap_set_module_state(cmis_module_state_t state);

/******************************************************************************
* Function : cmis_regmap_get_module_state
* Arthur: Venom
* Purpose: Get current module state from register map
* parameter: void -> cmis_module_state_t
* memo: None
**********************************************************************************/
cmis_module_state_t cmis_regmap_get_module_state(void);

/******************************************************************************
* Function : cmis_regmap_commit_write
* Arthur: Venom
* Purpose: Synchronize written bytes from Shadow Window back into CMIS page storage
* parameter: uint8_t reg_offset, uint16_t len -> void
* memo: None
**********************************************************************************/
void cmis_regmap_commit_write(uint8_t reg_offset, uint16_t len);

/******************************************************************************
* Function : cmis_regmap_update_telemetry
* Arthur: Venom
* Purpose: Update telemetry data in Lower Page and Upper Page 10h
* parameter: float temp_c, float vcc_volts, const uint16_t opt_power_uW[8], const uint16_t ldd_current_mA[8] -> void
* memo: None
**********************************************************************************/
void cmis_regmap_update_telemetry(float temp_c, float vcc_volts,
                                  const uint16_t opt_power_uW[8],
                                  const uint16_t ldd_current_mA[8]);

/******************************************************************************
* Function : cmis_regmap_set_interrupt
* Arthur: Venom
* Purpose: Set or clear a global interrupt flag in Lower Page Byte 8
* parameter: uint8_t flag, bool active -> void
* memo: None
**********************************************************************************/
void cmis_regmap_set_interrupt(uint8_t flag, bool active);

/******************************************************************************
* Function : cmis_regmap_dump_page
* Arthur: Venom
* Purpose: Dump the contents of a specified page for diagnostic console display
* parameter: uint16_t page_num -> void
* memo: None
**********************************************************************************/
void cmis_regmap_dump_page(uint16_t page_num);

/******************************************************************************
* Function : cmis_regmap_set_laser_active_mask
* Arthur: Venom
* Purpose: Update 8-channel laser active status mask in Lower Page 0x1A
* parameter: uint8_t active_mask -> void
* memo: None
**********************************************************************************/
void cmis_regmap_set_laser_active_mask(uint8_t active_mask);

/******************************************************************************
* Function : cmis_regmap_get_laser_active_mask
* Arthur: Venom
* Purpose: Get 8-channel laser active status mask from Lower Page 0x1A
* parameter: void -> uint8_t
* memo: None
**********************************************************************************/
uint8_t cmis_regmap_get_laser_active_mask(void);

/******************************************************************************
* Function : cmis_regmap_get_txdis_mask
* Arthur: Venom
* Purpose: Read channel TxDisable mask from Upper Page 02h (0x82)
* parameter: void -> uint8_t
* memo: None
**********************************************************************************/
uint8_t cmis_regmap_get_txdis_mask(void);

/******************************************************************************
* Function : cmis_regmap_get_lowpwr_override
* Arthur: Venom
* Purpose: Read LowPwr Override request from Upper Page 02h (0x80)
* parameter: void -> uint8_t
* memo: None
**********************************************************************************/
uint8_t cmis_regmap_get_lowpwr_override(void);

/******************************************************************************
* Function : cmis_regmap_get_lane_telemetry
* Arthur: Venom
* Purpose: Read 16-bit optical power and laser bias for specified lane from Page 10h
* parameter: uint8_t lane, uint16_t *pwr_0_1uW, uint16_t *bias_2uA -> bool
* memo: None
**********************************************************************************/
bool cmis_regmap_get_lane_telemetry(uint8_t lane, uint16_t *pwr_0_1uW, uint16_t *bias_2uA);

#ifdef __cplusplus
}
#endif

#endif /* CMIS_REGMAP_H */
