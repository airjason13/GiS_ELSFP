/**
  ******************************************************************************
  * @file    bsp_i3c_gpdma.h
  * @brief   BSP I3C Target with GPDMA & CMIS 5.4 Shadow Memory for STM32H533
  ******************************************************************************
  */
#ifndef BSP_I3C_GPDMA_H
#define BSP_I3C_GPDMA_H

#include "stm32h5xx_hal.h"
#include "stm32h5xx_ll_i3c.h"
#include "stm32h5xx_ll_dma.h"
#include "cmis_regmap.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define I3C1_STATIC_ADDR             0x50

/* Event flags for CLI reporting */
#define I3C_NOTIFY_DAU               (1 << 0)
#define I3C_NOTIFY_RSTACT            (1 << 1)
#define I3C_NOTIFY_GETSTATUS         (1 << 2)
#define I3C_NOTIFY_GETx              (1 << 3)
#define I3C_NOTIFY_ENEC_DISEC        (1 << 4)
#define I3C_NOTIFY_SETMWL            (1 << 5)
#define I3C_NOTIFY_SETMRL            (1 << 6)
#define I3C_NOTIFY_IBIEND            (1 << 7)

/******************************************************************************
* Function : bsp_i3c_gpdma_init
* Arthur: Venom
* Purpose: Initialize I3C1 Peripheral, GPIOs, Clocks, GPDMA1 Channels, and CMIS Regmap
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_init(void);

/******************************************************************************
* Function : bsp_i3c_gpdma_reset
* Arthur: Venom
* Purpose: Reset I3C1 Target and DMA to clean initial listen state
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_reset(void);

/******************************************************************************
* Function : bsp_i3c_gpdma_stop
* Arthur: Venom
* Purpose: Stop I3C1 target peripheral, interrupts, and DMA before mode switch
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_stop(void);

/******************************************************************************
* Function : bsp_i3c_gpdma_request_hotjoin
* Arthur: Venom
* Purpose: Request Hot-Join broadcast (Address 0x02) to notify Controller
* parameter: void -> HAL_StatusTypeDef
* memo: None
**********************************************************************************/
HAL_StatusTypeDef bsp_i3c_gpdma_request_hotjoin(void);

/******************************************************************************
* Function : bsp_i3c_gpdma_trigger_ibi
* Arthur: Venom
* Purpose: Send In-Band Interrupt (IBI) with 1-byte MDB payload
* parameter: uint8_t mdb -> HAL_StatusTypeDef
* memo: None
**********************************************************************************/
HAL_StatusTypeDef bsp_i3c_gpdma_trigger_ibi(uint8_t mdb);

/******************************************************************************
* Function : bsp_i3c_gpdma_assign_da
* Arthur: Venom
* Purpose: Pre-assign Dynamic Address directly
* parameter: uint8_t da -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_assign_da(uint8_t da);

/******************************************************************************
* Function : bsp_i3c_gpdma_is_da_assigned
* Arthur: Venom
* Purpose: Check if Target has an active Dynamic Address
* parameter: void -> bool
* memo: None
**********************************************************************************/
bool bsp_i3c_gpdma_is_da_assigned(void);

/******************************************************************************
* Function : bsp_i3c_gpdma_get_dynamic_address
* Arthur: Venom
* Purpose: Get currently active 7-bit Dynamic Address (or 0 if unassigned)
* parameter: void -> uint8_t
* memo: None
**********************************************************************************/
uint8_t bsp_i3c_gpdma_get_dynamic_address(void);

/******************************************************************************
* Function : bsp_i3c_gpdma_get_events
* Arthur: Venom
* Purpose: Get and clear pending event flags
* parameter: void -> uint32_t
* memo: None
**********************************************************************************/
uint32_t bsp_i3c_gpdma_get_events(void);

/******************************************************************************
* Function : bsp_i3c_gpdma_get_and_clear_error
* Arthur: Venom
* Purpose: Get and clear last bus error
* parameter: void -> uint32_t
* memo: None
**********************************************************************************/
uint32_t bsp_i3c_gpdma_get_and_clear_error(void);

/******************************************************************************
* Function : bsp_i3c_gpdma_get_write_event
* Arthur: Venom
* Purpose: Check if a Master Write transfer occurred and retrieve payload
* parameter: uint8_t *reg, uint16_t *len, uint8_t *data, uint16_t max_len -> bool
* memo: None
**********************************************************************************/
bool bsp_i3c_gpdma_get_write_event(uint8_t *reg, uint16_t *len, uint8_t *data, uint16_t max_len);

/******************************************************************************
* Function : bsp_i3c_gpdma_get_read_event
* Arthur: Venom
* Purpose: Check if a Master Read transfer occurred and retrieve read info
* parameter: uint8_t *reg, uint16_t *len -> bool
* memo: None
**********************************************************************************/
bool bsp_i3c_gpdma_get_read_event(uint8_t *reg, uint16_t *len);

/******************************************************************************
* Function : bsp_i3c_gpdma_ev_irq_handler
* Arthur: Venom
* Purpose: I3C1 Event IRQ Handler (called from stm32h5xx_it.c)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_ev_irq_handler(void);

/******************************************************************************
* Function : bsp_i3c_gpdma_er_irq_handler
* Arthur: Venom
* Purpose: I3C1 Error IRQ Handler (called from stm32h5xx_it.c)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_er_irq_handler(void);

/******************************************************************************
* Function : bsp_i3c_gpdma_tx_dma_irq_handler
* Arthur: Venom
* Purpose: GPDMA1 Channel 0 IRQ Handler (called from stm32h5xx_it.c)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_tx_dma_irq_handler(void);

/******************************************************************************
* Function : bsp_i3c_gpdma_dump_hw_regs
* Arthur: Venom
* Purpose: Diagnostic print of I3C & GPDMA hardware registers
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_dump_hw_regs(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_I3C_GPDMA_H */
