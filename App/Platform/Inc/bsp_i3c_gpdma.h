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

/**
 * @brief Initialize I3C1 Peripheral, GPIOs, Clocks, GPDMA1 Channels, and CMIS Regmap.
 */
void bsp_i3c_gpdma_init(void);

/**
 * @brief Reset I3C1 Target and DMA to clean initial listen state.
 */
void bsp_i3c_gpdma_reset(void);

/**
 * @brief Stop I3C1 target peripheral, interrupts, and DMA before mode switch.
 */
void bsp_i3c_gpdma_stop(void);

/**
 * @brief Request Hot-Join broadcast (Address 0x02) to notify Controller.
 */
HAL_StatusTypeDef bsp_i3c_gpdma_request_hotjoin(void);

/**
 * @brief Send In-Band Interrupt (IBI) with 1-byte MDB payload.
 */
HAL_StatusTypeDef bsp_i3c_gpdma_trigger_ibi(uint8_t mdb);

/**
 * @brief Pre-assign Dynamic Address directly.
 */
void bsp_i3c_gpdma_assign_da(uint8_t da);

/**
 * @brief Check if Target has an active Dynamic Address.
 */
bool bsp_i3c_gpdma_is_da_assigned(void);

/**
 * @brief Get currently active 7-bit Dynamic Address (or 0 if unassigned).
 */
uint8_t bsp_i3c_gpdma_get_dynamic_address(void);

/**
 * @brief Get and clear pending event flags.
 */
uint32_t bsp_i3c_gpdma_get_events(void);

/**
 * @brief Get and clear last bus error.
 */
uint32_t bsp_i3c_gpdma_get_and_clear_error(void);

/**
 * @brief Check if a Master Write transfer occurred and retrieve payload.
 */
bool bsp_i3c_gpdma_get_write_event(uint8_t *reg, uint16_t *len, uint8_t *data, uint16_t max_len);

/**
 * @brief Check if a Master Read transfer occurred and retrieve read info.
 */
bool bsp_i3c_gpdma_get_read_event(uint8_t *reg, uint16_t *len);

/**
 * @brief I3C1 Event IRQ Handler (called from stm32h5xx_it.c).
 */
void bsp_i3c_gpdma_ev_irq_handler(void);

/**
 * @brief I3C1 Error IRQ Handler (called from stm32h5xx_it.c).
 */
void bsp_i3c_gpdma_er_irq_handler(void);

/**
 * @brief GPDMA1 Channel 0 IRQ Handler (called from stm32h5xx_it.c).
 */
void bsp_i3c_gpdma_tx_dma_irq_handler(void);

/**
 * @brief Diagnostic print of I3C & GPDMA hardware registers.
 */
void bsp_i3c_gpdma_dump_hw_regs(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_I3C_GPDMA_H */
