/**
  ******************************************************************************
  * @file    bsp_mode_switch.h
  * @brief   Dynamic Hardware Pin & Peripheral Mode Switcher (I3C1 <-> I2C1)
  *          Switches STM32H533 PB6 (SCL) and PB7 (SDA) between:
  *            - GPIO_AF3_I3C1 (Push-Pull, 3.0MHz SDR GPDMA)
  *            - GPIO_AF4_I2C1 (Open-Drain, 400kHz Slave Addr 0x50)
  ******************************************************************************
  */
#ifndef BSP_MODE_SWITCH_H
#define BSP_MODE_SWITCH_H

#include "stm32h5xx_hal.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BUS_MODE_I3C = 0,
    BUS_MODE_I2C = 1
} bus_mode_t;

/******************************************************************************
* Function : bsp_mode_switch_init
* Arthur: Venom
* Purpose: Initialize mode switcher and start in initial_mode
* parameter: bus_mode_t initial_mode -> void
* memo: None
**********************************************************************************/
void bsp_mode_switch_init(bus_mode_t initial_mode);

/******************************************************************************
* Function : bsp_mode_switch_process
* Arthur: Venom
* Purpose: Main loop state machine processing for deferred ISR mode switch requests
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_mode_switch_process(void);

/******************************************************************************
* Function : bsp_mode_switch_to_i2c
* Arthur: Venom
* Purpose: Immediately switch PB6/PB7 hardware to I2C1 Slave (0x50)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_mode_switch_to_i2c(void);

/******************************************************************************
* Function : bsp_mode_switch_to_i3c
* Arthur: Venom
* Purpose: Immediately switch PB6/PB7 hardware to I3C1 Target (LISTEN Mode)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_mode_switch_to_i3c(void);

/******************************************************************************
* Function : bsp_mode_switch_request_i2c
* Arthur: Venom
* Purpose: Asynchronously request switch to I2C (callable from I3C RSTDAA ISR)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_mode_switch_request_i2c(void);

/******************************************************************************
* Function : bsp_mode_switch_request_i3c
* Arthur: Venom
* Purpose: Asynchronously request switch to I3C (callable from I2C Reg 0x7C write ISR)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_mode_switch_request_i3c(void);

/******************************************************************************
* Function : bsp_mode_switch_has_pending
* Arthur: Venom
* Purpose: Check whether a deferred I2C/I3C mode switch request is currently pending
* parameter: void -> bool (true if switch pending)
* memo: Used by HostMgmtTask to skip sleeping when a handover is queued
**********************************************************************************/
bool bsp_mode_switch_has_pending(void);

/******************************************************************************
* Function : bsp_mode_switch_get_current_mode
* Arthur: Venom
* Purpose: Get currently active bus mode (BUS_MODE_I3C or BUS_MODE_I2C)
* parameter: void -> bus_mode_t
* memo: None
**********************************************************************************/
bus_mode_t bsp_mode_switch_get_current_mode(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_MODE_SWITCH_H */
