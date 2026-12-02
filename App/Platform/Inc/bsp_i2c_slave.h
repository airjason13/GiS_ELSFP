/**
  ******************************************************************************
  * @file    bsp_i2c_slave.h
  * @brief   BSP I2C Slave Interface for STM32H533
  *          Listens on PB6/PB7 at standard CMIS 0x50 7-bit address.
  *          Provides seamless access to shared CMIS 5.4 Shadow Memory.
  ******************************************************************************
  */
#ifndef BSP_I2C_SLAVE_H
#define BSP_I2C_SLAVE_H

#include "stm32h5xx_hal.h"
#include "stm32h5xx_ll_i2c.h"
#include "cmis_regmap.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define I2C1_SLAVE_ADDRESS_7BIT            0x50
#define I2C1_SLAVE_ADDRESS_I3C_SNOOP_7BIT  0x7E

/* GPIO Pins for I2C1 Slave: PB6 SCL / PB7 SDA */
#define I2C1_SCL_PIN                 GPIO_PIN_6
#define I2C1_SDA_PIN                 GPIO_PIN_7
#define I2C1_GPIO_PORT               GPIOB
#define I2C1_GPIO_AF                 GPIO_AF4_I2C1

/******************************************************************************
* Function : bsp_i2c_slave_init
* Arthur: Venom
* Purpose: Initialize and start I2C1 peripheral in Slave mode at address 0x50 on PB6/PB7
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i2c_slave_init(void);

/******************************************************************************
* Function : bsp_i2c_slave_stop
* Arthur: Venom
* Purpose: Disable I2C1 peripheral and interrupts before handoff to I3C1
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i2c_slave_stop(void);

/******************************************************************************
* Function : bsp_i2c_slave_ev_irq_handler
* Arthur: Venom
* Purpose: I2C1 Event Interrupt Service Routine for address matching, RX/TX, and STOP events
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i2c_slave_ev_irq_handler(void);

/******************************************************************************
* Function : bsp_i2c_slave_er_irq_handler
* Arthur: Venom
* Purpose: I2C1 Error Interrupt Service Routine for bus error and arbitration loss handling
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i2c_slave_er_irq_handler(void);

/******************************************************************************
* Function : bsp_i2c_slave_get_rx_count
* Arthur: Venom
* Purpose: Get total bytes received from I2C Host
* parameter: void -> uint32_t
* memo: None
**********************************************************************************/
uint32_t bsp_i2c_slave_get_rx_count(void);

/******************************************************************************
* Function : bsp_i2c_slave_get_tx_count
* Arthur: Venom
* Purpose: Get total bytes transmitted to I2C Host
* parameter: void -> uint32_t
* memo: None
**********************************************************************************/
uint32_t bsp_i2c_slave_get_tx_count(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_I2C_SLAVE_H */
