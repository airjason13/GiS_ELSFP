#ifndef PLATFORM_I2C_H
#define PLATFORM_I2C_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Hardware Binding Summary (Option A, Zero-Conflict on NUCLEO-H533RE MB1814C):
 * - Peripheral : I2C2 Master (Kernel Clock: HSI 64 MHz, immune to PLL1 changes)
 * - SCL / SDA  : PB10 (CN10-25 / D6) / PB12 (CN10-16), GPIO_AF4_I2C2, Open-Drain
 * - GPDMA1     : Channel 1 (I2C2_TX, Req 16), Channel 2 (I2C2_RX, Req 15)
 * - NVIC Prio  : 6 (>= configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY = 5, below Host I3C1/I2C1 = 5)
 * - Concurrency: Priority-inheritance FreeRTOS Mutex + Binary Semaphore completion
 * - Resilience : Automatic & manual 9-Clock GPIO SCL Bus Recovery + STOP + HW Re-init
 */

typedef enum {
    I2C_STATUS_OK = 0,
    I2C_STATUS_INVALID_ARG,
    I2C_STATUS_NOT_INITIALIZED,
    I2C_STATUS_BUSY,
    I2C_STATUS_NACK,
    I2C_STATUS_ARB_LOST,
    I2C_STATUS_BUS_ERROR,
    I2C_STATUS_TIMEOUT,
    I2C_STATUS_ERROR
} I2cStatus_t;

typedef enum {
    I2C_SPEED_100KHZ = 0,
    I2C_SPEED_400KHZ,
    I2C_SPEED_1MHZ
} I2cSpeed_t;

typedef enum {
    I2C_REG_ADDR_8BIT  = 1,
    I2C_REG_ADDR_16BIT = 2
} I2cRegAddrSize_t;

typedef struct {
    uint32_t   tx_count;
    uint32_t   rx_count;
    uint32_t   dma_xfer_count;
    uint32_t   it_xfer_count;
    uint32_t   nack_count;
    uint32_t   timeout_count;
    uint32_t   bus_err_count;
    uint32_t   recovery_count;
    uint32_t   last_hal_error;
    I2cSpeed_t speed;
    bool       scl_high;
    bool       sda_high;
    bool       initialized;
} I2cStats_t;

/******************************************************************************
* Function : i2c_init
* Arthur: Venom
* Purpose: Initialize I2C2 Master (PB10/PB12), GPDMA1 Ch1/Ch2, NVIC, and RTOS sync primitives
* parameter: I2cSpeed_t speed -> bool (true on success)
* memo: Call once after osKernelInitialize() and before tasks access the bus
**********************************************************************************/
bool i2c_init(I2cSpeed_t speed);

/******************************************************************************
* Function : i2c_is_ready
* Arthur: Venom
* Purpose: Query whether I2C2 Master driver is initialized and HAL state is READY
* parameter: void -> bool
* memo: Ready-state query only; does not reserve the bus mutex
**********************************************************************************/
bool i2c_is_ready(void);

/******************************************************************************
* Function : i2c_set_speed
* Arthur: Venom
* Purpose: Thread-safely reconfigure I2C2 Master SCL clock speed (100kHz/400kHz/1MHz)
* parameter: I2cSpeed_t speed -> I2cStatus_t
* memo: Acquires bus mutex before re-initializing TIMINGR
**********************************************************************************/
I2cStatus_t i2c_set_speed(I2cSpeed_t speed);

/******************************************************************************
* Function : i2c_is_device_ready
* Arthur: Venom
* Purpose: Probe whether a 7-bit I2C slave acknowledges on I2C2 bus
* parameter: uint8_t dev_addr_7bit, uint32_t trials, uint32_t timeout_ms -> I2cStatus_t
* memo: dev_addr_7bit is unshifted 7-bit address (0x08..0x77)
**********************************************************************************/
I2cStatus_t i2c_is_device_ready(uint8_t dev_addr_7bit, uint32_t trials, uint32_t timeout_ms);

/******************************************************************************
* Function : i2c_write
* Arthur: Venom
* Purpose: Thread-safe raw I2C2 Master write transfer using IT (short) or GPDMA (burst)
* parameter: uint8_t dev_addr_7bit, const uint8_t *data, size_t length, uint32_t timeout_ms -> I2cStatus_t
* memo: Task/startup context only, not ISR; length 1..65534, finite timeout_ms (< UINT32_MAX)
**********************************************************************************/
I2cStatus_t i2c_write(uint8_t dev_addr_7bit, const uint8_t *data, size_t length, uint32_t timeout_ms);

/******************************************************************************
* Function : i2c_read
* Arthur: Venom
* Purpose: Thread-safe raw I2C2 Master read transfer using IT (short) or GPDMA (burst)
* parameter: uint8_t dev_addr_7bit, uint8_t *data, size_t length, uint32_t timeout_ms -> I2cStatus_t
* memo: Task/startup context only, not ISR; length 1..65534, finite timeout_ms (< UINT32_MAX)
**********************************************************************************/
I2cStatus_t i2c_read(uint8_t dev_addr_7bit, uint8_t *data, size_t length, uint32_t timeout_ms);

/******************************************************************************
* Function : i2c_mem_write
* Arthur: Venom
* Purpose: Thread-safe I2C2 register/memory write (8-bit or 16-bit internal address)
* parameter: uint8_t dev_addr_7bit, uint16_t reg_addr, I2cRegAddrSize_t addr_size, const uint8_t *data, size_t length, uint32_t timeout_ms -> I2cStatus_t
* memo: Ideal for Laser Driver and TEC controller register writes
**********************************************************************************/
I2cStatus_t i2c_mem_write(uint8_t dev_addr_7bit, uint16_t reg_addr, I2cRegAddrSize_t addr_size,
                          const uint8_t *data, size_t length, uint32_t timeout_ms);

/******************************************************************************
* Function : i2c_mem_read
* Arthur: Venom
* Purpose: Thread-safe I2C2 register/memory read with atomic Repeated Start
* parameter: uint8_t dev_addr_7bit, uint16_t reg_addr, I2cRegAddrSize_t addr_size, uint8_t *data, size_t length, uint32_t timeout_ms -> I2cStatus_t
* memo: Uses Repeated Start without intermediate STOP; ideal for Laser Driver and TEC reads
**********************************************************************************/
I2cStatus_t i2c_mem_read(uint8_t dev_addr_7bit, uint16_t reg_addr, I2cRegAddrSize_t addr_size,
                         uint8_t *data, size_t length, uint32_t timeout_ms);

/******************************************************************************
* Function : i2c_bus_recover
* Arthur: Venom
* Purpose: Perform 9-clock GPIO SCL bit-bang Bus Recovery + STOP and re-init I2C2 hardware
* parameter: void -> I2cStatus_t
* memo: Safely releases slaves holding SDA low after mid-frame reset or noise glitch
**********************************************************************************/
I2cStatus_t i2c_bus_recover(void);

/******************************************************************************
* Function : i2c_get_stats
* Arthur: Venom
* Purpose: Retrieve I2C2 transfer counters, error statistics, and live SCL/SDA line levels
* parameter: I2cStats_t *stats -> bool (true on success)
* memo: None
**********************************************************************************/
bool i2c_get_stats(I2cStats_t *stats);

/******************************************************************************
* Function : i2c_status_to_str
* Arthur: Venom
* Purpose: Convert I2cStatus_t enum code to human-readable string for CLI/logging
* parameter: I2cStatus_t status -> const char *
* memo: None
**********************************************************************************/
const char *i2c_status_to_str(I2cStatus_t status);

/* ==================== IRQ Dispatch Hooks (called from stm32h5xx_it.c) ==================== */

/******************************************************************************
* Function : platform_i2c2_ev_irq_handler
* Arthur: Venom
* Purpose: Dispatch I2C2 Event interrupt to STM32 HAL I2C handler
* parameter: void -> void
* memo: Called from I2C2_EV_IRQHandler in stm32h5xx_it.c
**********************************************************************************/
void platform_i2c2_ev_irq_handler(void);

/******************************************************************************
* Function : platform_i2c2_er_irq_handler
* Arthur: Venom
* Purpose: Dispatch I2C2 Error interrupt to STM32 HAL I2C handler
* parameter: void -> void
* memo: Called from I2C2_ER_IRQHandler in stm32h5xx_it.c
**********************************************************************************/
void platform_i2c2_er_irq_handler(void);

/******************************************************************************
* Function : platform_i2c2_tx_dma_irq_handler
* Arthur: Venom
* Purpose: Dispatch GPDMA1 Channel 1 interrupt for I2C2 TX DMA
* parameter: void -> void
* memo: Called from GPDMA1_Channel1_IRQHandler in stm32h5xx_it.c
**********************************************************************************/
void platform_i2c2_tx_dma_irq_handler(void);

/******************************************************************************
* Function : platform_i2c2_rx_dma_irq_handler
* Arthur: Venom
* Purpose: Dispatch GPDMA1 Channel 2 interrupt for I2C2 RX DMA
* parameter: void -> void
* memo: Called from GPDMA1_Channel2_IRQHandler in stm32h5xx_it.c
**********************************************************************************/
void platform_i2c2_rx_dma_irq_handler(void);

#ifdef __cplusplus
}
#endif

#endif /* PLATFORM_I2C_H */
