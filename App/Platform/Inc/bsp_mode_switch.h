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

#define MODE_SWITCH_I3C_UPGRADE_REG   0x7C
#define MODE_SWITCH_I3C_UPGRADE_VAL   0x3C

/**
 * @brief Initialize mode switcher and start in initial_mode.
 */
void bsp_mode_switch_init(bus_mode_t initial_mode);

/**
 * @brief Main loop state machine processing for deferred ISR mode switch requests.
 */
void bsp_mode_switch_process(void);

/**
 * @brief Immediately switch PB6/PB7 hardware to I2C1 Slave (0x50).
 */
void bsp_mode_switch_to_i2c(void);

/**
 * @brief Immediately switch PB6/PB7 hardware to I3C1 Target (LISTEN Mode).
 */
void bsp_mode_switch_to_i3c(void);

/**
 * @brief Asynchronously request switch to I2C (callable from I3C RSTDAA ISR).
 */
void bsp_mode_switch_request_i2c(void);

/**
 * @brief Asynchronously request switch to I3C (callable from I2C Reg 0x7C write ISR).
 */
void bsp_mode_switch_request_i3c(void);

/**
 * @brief Get currently active bus mode (BUS_MODE_I3C or BUS_MODE_I2C).
 */
bus_mode_t bsp_mode_switch_get_current_mode(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_MODE_SWITCH_H */
