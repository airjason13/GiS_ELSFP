/**
  ******************************************************************************
  * @file    platform_i2c.c
  * @brief   STM32H533 Platform I2C2 Master Driver (Option A: PB10 SCL / PB12 SDA)
  *          Self-contained RCC/GPIO/GPDMA1/NVIC initialization with FreeRTOS
  *          priority-inheritance Mutex, Interrupt/DMA hybrid transfers, and
  *          9-clock GPIO Bus Recovery for Laser Driver and TEC IC control.
  ******************************************************************************
  */
#include "platform_i2c.h"
#include "platform_rtos.h"
#include "main.h"
#include "cmsis_os2.h"
#include <stddef.h>

/* ==================== Hardware Pin & Resource Definitions ==================== */
#define I2C2_GPIO_PORT               GPIOB
#define I2C2_SCL_PIN                 GPIO_PIN_10   /* LQFP64 #29, CN10 Pin 25 / Arduino D6 */
#define I2C2_SDA_PIN                 GPIO_PIN_12   /* LQFP64 #33, CN10 Pin 16 (ST Morpho)  */
#define I2C2_GPIO_AF                 GPIO_AF4_I2C2

/* NVIC Priority 6:
 * - Strictly >= configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY (5) for FreeRTOS ISR API safety
 * - Lower preemption urgency than Host I3C1/I2C1 Client (Priority 5) so internal
 *   Laser/TEC bus traffic never stalls Host CMIS management responses. */
#define I2C2_NVIC_PRIORITY           6U

/* Transfers >= 4 bytes automatically use GPDMA1 Ch1/Ch2; shorter 1..3 byte register
 * transfers use direct I2C2 IT to avoid DMA descriptor setup overhead. */
#define PLATFORM_I2C_DMA_MIN_BYTES   4U

/* Maximum wait for mutex acquisition during Bus Recovery / speed change (ms) */
#define I2C2_CTRL_LOCK_TIMEOUT_MS    200U

/* I2C2 TIMINGR values calculated for HSI 64 MHz Kernel Clock (Analog Filter ON, DNF=0):
 *   t_I2CCLK = 15.625 ns, t_SYNC1 + t_SYNC2 ~ 262 ns
 *   - 100 kHz: PRESC=3 (62.5ns),  SCLDEL=9, SDADEL=2, SCLH=0x43 (4.25us), SCLL=0x54 (5.31us) -> ~100 kHz
 *   - 400 kHz: PRESC=1 (31.25ns), SCLDEL=8, SDADEL=2, SCLH=0x16 (0.72us), SCLL=0x2F (1.50us) -> ~387 kHz
 *   - 1 MHz  : PRESC=0 (15.63ns), SCLDEL=6, SDADEL=1, SCLH=0x11 (0.28us), SCLL=0x22 (0.55us) -> ~972 kHz */
#define I2C2_TIMING_100KHZ_HSI64M    0x30924354UL
#define I2C2_TIMING_400KHZ_HSI64M    0x1082162FUL
#define I2C2_TIMING_1MHZ_HSI64M      0x00611122UL

/* ==================== Internal State & Handles ==================== */
static I2C_HandleTypeDef s_hi2c2;
static DMA_HandleTypeDef s_hdma_i2c2_tx;
static DMA_HandleTypeDef s_hdma_i2c2_rx;

static PlatformMutex_t   s_i2c_mutex   = NULL;
static osSemaphoreId_t   s_xfer_sem    = NULL;

static volatile I2cStatus_t s_xfer_status = I2C_STATUS_OK;
static volatile uint32_t    s_last_hal_err = HAL_I2C_ERROR_NONE;

static I2cSpeed_t s_current_speed = I2C_SPEED_400KHZ;
static bool       s_initialized   = false;

static struct {
    uint32_t tx_count;
    uint32_t rx_count;
    uint32_t dma_xfer_count;
    uint32_t it_xfer_count;
    uint32_t nack_count;
    uint32_t timeout_count;
    uint32_t bus_err_count;
    uint32_t recovery_count;
} s_stats;

/* ==================== Private Helper Prototypes ==================== */

/******************************************************************************
* Function : i2c_delay_us
* Arthur: Venom
* Purpose: Short microsecond busy-wait for 9-clock GPIO Bus Recovery timing (~100 kHz)
* parameter: uint32_t us -> void
* memo: Uses CPU cycle loop calibrated from SystemCoreClock (250 MHz)
**********************************************************************************/
static void i2c_delay_us(uint32_t us);

/******************************************************************************
* Function : i2c_speed_to_timing
* Arthur: Venom
* Purpose: Map logical I2cSpeed_t enum to verified STM32H533 TIMINGR value (HSI 64 MHz)
* parameter: I2cSpeed_t speed -> uint32_t
* memo: Falls back to 400 kHz timing on invalid enum
**********************************************************************************/
static uint32_t i2c_speed_to_timing(I2cSpeed_t speed);

/******************************************************************************
* Function : i2c_ms_to_ticks
* Arthur: Venom
* Purpose: Convert finite millisecond timeout to CMSIS-RTOS2 kernel ticks
* parameter: uint32_t timeout_ms -> uint32_t
* memo: Clamps to UINT32_MAX - 1 to avoid accidentally passing osWaitForever
**********************************************************************************/
static uint32_t i2c_ms_to_ticks(uint32_t timeout_ms);

/******************************************************************************
* Function : i2c_hal_error_to_status
* Arthur: Venom
* Purpose: Translate STM32 HAL I2C error bitmask into platform I2cStatus_t
* parameter: uint32_t hal_err -> I2cStatus_t
* memo: Prioritizes NACK (AF) -> ARLO -> BERR -> TIMEOUT -> ERROR
**********************************************************************************/
static I2cStatus_t i2c_hal_error_to_status(uint32_t hal_err);

/******************************************************************************
* Function : i2c_convert_hal_status
* Arthur: Venom
* Purpose: Convert synchronous HAL_StatusTypeDef return value into I2cStatus_t
* parameter: HAL_StatusTypeDef hal_st, uint32_t hal_err -> I2cStatus_t
* memo: None
**********************************************************************************/
static I2cStatus_t i2c_convert_hal_status(HAL_StatusTypeDef hal_st, uint32_t hal_err);

/******************************************************************************
* Function : i2c_configure_gpio_af
* Arthur: Venom
* Purpose: Configure PB10 (SCL) and PB12 (SDA) as AF4 Open-Drain for I2C2 operation
* parameter: void -> void
* memo: Enables internal pull-up as safety guard; external 2.2k~4.7k pull-up still recommended
**********************************************************************************/
static void i2c_configure_gpio_af(void);

/******************************************************************************
* Function : i2c_hw_init
* Arthur: Venom
* Purpose: Configure RCC (HSI 64 MHz), GPIO, GPDMA1 Ch1/Ch2, I2C2 peripheral, and NVIC
* parameter: I2cSpeed_t speed -> bool
* memo: Caller must hold s_i2c_mutex (or call during single-threaded startup)
**********************************************************************************/
static bool i2c_hw_init(I2cSpeed_t speed);

/******************************************************************************
* Function : i2c_recover_locked
* Arthur: Venom
* Purpose: Execute 9-clock GPIO bit-bang Bus Recovery + STOP + full I2C2 HW re-init
* parameter: void -> I2cStatus_t
* memo: Caller MUST already hold s_i2c_mutex (or be in single-threaded startup)
**********************************************************************************/
static I2cStatus_t i2c_recover_locked(void);

/******************************************************************************
* Function : i2c_check_common_args
* Arthur: Venom
* Purpose: Validate common I2C transfer parameters and runtime context
* parameter: uint8_t dev_addr_7bit, const void *data, size_t length, uint32_t timeout_ms -> I2cStatus_t
* memo: Rejects ISR context, 7-bit address > 0x7F, NULL data, length 0/>=UINT16_MAX, UINT32_MAX timeout
**********************************************************************************/
static I2cStatus_t i2c_check_common_args(uint8_t dev_addr_7bit, const void *data,
                                         size_t length, uint32_t timeout_ms);

/******************************************************************************
* Function : i2c_lock_bus
* Arthur: Venom
* Purpose: Acquire I2C2 bus mutex when RTOS scheduler is running
* parameter: uint32_t timeout_ms, bool *locked_out -> I2cStatus_t
* memo: No-op with *locked_out=false during pre-scheduler startup
**********************************************************************************/
static I2cStatus_t i2c_lock_bus(uint32_t timeout_ms, bool *locked_out);

/******************************************************************************
* Function : i2c_unlock_bus
* Arthur: Venom
* Purpose: Release I2C2 bus mutex if previously acquired by i2c_lock_bus
* parameter: bool locked -> void
* memo: None
**********************************************************************************/
static void i2c_unlock_bus(bool locked);

/******************************************************************************
* Function : i2c_wait_async_completion
* Arthur: Venom
* Purpose: Wait on completion semaphore after starting non-blocking I2C2 IT/DMA transfer
* parameter: uint32_t timeout_ms -> I2cStatus_t
* memo: Automatically triggers Bus Recovery on timeout or fatal bus/DMA fault
**********************************************************************************/
static I2cStatus_t i2c_wait_async_completion(uint32_t timeout_ms);

/******************************************************************************
* Function : i2c_handle_sync_result
* Arthur: Venom
* Purpose: Update statistics and trigger recovery if needed after pre-scheduler blocking call
* parameter: HAL_StatusTypeDef hal_st, bool is_read -> I2cStatus_t
* memo: Used only before osKernelStart()
**********************************************************************************/
static I2cStatus_t i2c_handle_sync_result(HAL_StatusTypeDef hal_st, bool is_read);

/* ==================== Private Helper Implementations ==================== */

/******************************************************************************
* Function : i2c_delay_us
* Arthur: Venom
* Purpose: Short microsecond busy-wait for 9-clock GPIO Bus Recovery timing (~100 kHz)
* parameter: uint32_t us -> void
* memo: Uses CPU cycle loop calibrated from SystemCoreClock (250 MHz)
**********************************************************************************/
static void i2c_delay_us(uint32_t us)
{
    /* ~4 CPU cycles per decrement+branch iteration on Cortex-M33 with ICACHE */
    uint32_t loops_per_us = SystemCoreClock / 4000000UL;
    if (loops_per_us == 0U) {
        loops_per_us = 1U;
    }
    volatile uint32_t count = us * loops_per_us;
    while (count > 0U) {
        count--;
    }
}

/******************************************************************************
* Function : i2c_speed_to_timing
* Arthur: Venom
* Purpose: Map logical I2cSpeed_t enum to verified STM32H533 TIMINGR value (HSI 64 MHz)
* parameter: I2cSpeed_t speed -> uint32_t
* memo: Falls back to 400 kHz timing on invalid enum
**********************************************************************************/
static uint32_t i2c_speed_to_timing(I2cSpeed_t speed)
{
    switch (speed) {
    case I2C_SPEED_100KHZ: return I2C2_TIMING_100KHZ_HSI64M;
    case I2C_SPEED_400KHZ: return I2C2_TIMING_400KHZ_HSI64M;
    case I2C_SPEED_1MHZ:   return I2C2_TIMING_1MHZ_HSI64M;
    default:               return I2C2_TIMING_400KHZ_HSI64M;
    }
}

/******************************************************************************
* Function : i2c_ms_to_ticks
* Arthur: Venom
* Purpose: Convert finite millisecond timeout to CMSIS-RTOS2 kernel ticks
* parameter: uint32_t timeout_ms -> uint32_t
* memo: Clamps to UINT32_MAX - 1 to avoid accidentally passing osWaitForever
**********************************************************************************/
static uint32_t i2c_ms_to_ticks(uint32_t timeout_ms)
{
    uint64_t ticks = ((uint64_t)timeout_ms * osKernelGetTickFreq() + 999U) / 1000U;
    if (ticks == 0U && timeout_ms > 0U) {
        ticks = 1U;
    }
    if (ticks >= UINT32_MAX) {
        ticks = UINT32_MAX - 1U;
    }
    return (uint32_t)ticks;
}

/******************************************************************************
* Function : i2c_hal_error_to_status
* Arthur: Venom
* Purpose: Translate STM32 HAL I2C error bitmask into platform I2cStatus_t
* parameter: uint32_t hal_err -> I2cStatus_t
* memo: Prioritizes NACK (AF) -> ARLO -> BERR -> TIMEOUT -> ERROR
**********************************************************************************/
static I2cStatus_t i2c_hal_error_to_status(uint32_t hal_err)
{
    if ((hal_err & HAL_I2C_ERROR_AF) != 0U) {
        return I2C_STATUS_NACK;
    }
    if ((hal_err & HAL_I2C_ERROR_ARLO) != 0U) {
        return I2C_STATUS_ARB_LOST;
    }
    if ((hal_err & HAL_I2C_ERROR_BERR) != 0U) {
        return I2C_STATUS_BUS_ERROR;
    }
    if ((hal_err & HAL_I2C_ERROR_TIMEOUT) != 0U) {
        return I2C_STATUS_TIMEOUT;
    }
    return I2C_STATUS_ERROR;
}

/******************************************************************************
* Function : i2c_convert_hal_status
* Arthur: Venom
* Purpose: Convert synchronous HAL_StatusTypeDef return value into I2cStatus_t
* parameter: HAL_StatusTypeDef hal_st, uint32_t hal_err -> I2cStatus_t
* memo: None
**********************************************************************************/
static I2cStatus_t i2c_convert_hal_status(HAL_StatusTypeDef hal_st, uint32_t hal_err)
{
    switch (hal_st) {
    case HAL_OK:      return I2C_STATUS_OK;
    case HAL_BUSY:    return I2C_STATUS_BUSY;
    case HAL_TIMEOUT: return I2C_STATUS_TIMEOUT;
    default:          return i2c_hal_error_to_status(hal_err);
    }
}

/******************************************************************************
* Function : i2c_configure_gpio_af
* Arthur: Venom
* Purpose: Configure PB10 (SCL) and PB12 (SDA) as AF4 Open-Drain for I2C2 operation
* parameter: void -> void
* memo: Enables internal pull-up as safety guard; external 2.2k~4.7k pull-up still recommended
**********************************************************************************/
static void i2c_configure_gpio_af(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();

    gpio.Pin       = I2C2_SCL_PIN | I2C2_SDA_PIN;
    gpio.Mode      = GPIO_MODE_AF_OD;
    gpio.Pull      = GPIO_PULLUP;
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = I2C2_GPIO_AF;
    HAL_GPIO_Init(I2C2_GPIO_PORT, &gpio);
}

/******************************************************************************
* Function : i2c_hw_init
* Arthur: Venom
* Purpose: Configure RCC (HSI 64 MHz), GPIO, GPDMA1 Ch1/Ch2, I2C2 peripheral, and NVIC
* parameter: I2cSpeed_t speed -> bool
* memo: Caller must hold s_i2c_mutex (or call during single-threaded startup)
**********************************************************************************/
static bool i2c_hw_init(I2cSpeed_t speed)
{
    RCC_PeriphCLKInitTypeDef periph_clk = {0};

    /* 1. Select HSI (64 MHz) as I2C2 kernel clock so SCL timing stays deterministic
     *    regardless of future PLL1/PCLK1 changes. */
    periph_clk.PeriphClockSelection = RCC_PERIPHCLK_I2C2;
    periph_clk.I2c2ClockSelection   = RCC_I2C2CLKSOURCE_HSI;
    if (HAL_RCCEx_PeriphCLKConfig(&periph_clk) != HAL_OK) {
        return false;
    }

    /* 2. Enable peripheral & DMA clocks (GPDMA1 is shared with I3C1 Ch0) */
    __HAL_RCC_I2C2_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPDMA1_CLK_ENABLE();

    /* 3. Disable IRQs during hardware reconfiguration */
    HAL_NVIC_DisableIRQ(I2C2_EV_IRQn);
    HAL_NVIC_DisableIRQ(I2C2_ER_IRQn);
    HAL_NVIC_DisableIRQ(GPDMA1_Channel1_IRQn);
    HAL_NVIC_DisableIRQ(GPDMA1_Channel2_IRQn);

    /* 4. Configure PB10 (SCL) & PB12 (SDA) as AF4 Open-Drain */
    i2c_configure_gpio_af();

    /* 5. Configure GPDMA1 Channel 1 for I2C2 TX (Memory -> I2C2->TXDR) */
    s_hdma_i2c2_tx.Instance                  = GPDMA1_Channel1;
    s_hdma_i2c2_tx.Init.Request              = GPDMA1_REQUEST_I2C2_TX;
    s_hdma_i2c2_tx.Init.BlkHWRequest         = DMA_BREQ_SINGLE_BURST;
    s_hdma_i2c2_tx.Init.Direction            = DMA_MEMORY_TO_PERIPH;
    s_hdma_i2c2_tx.Init.SrcInc               = DMA_SINC_INCREMENTED;
    s_hdma_i2c2_tx.Init.DestInc              = DMA_DINC_FIXED;
    s_hdma_i2c2_tx.Init.SrcDataWidth         = DMA_SRC_DATAWIDTH_BYTE;
    s_hdma_i2c2_tx.Init.DestDataWidth        = DMA_DEST_DATAWIDTH_BYTE;
    s_hdma_i2c2_tx.Init.Priority             = DMA_LOW_PRIORITY_MID_WEIGHT;
    s_hdma_i2c2_tx.Init.SrcBurstLength       = 1U;
    s_hdma_i2c2_tx.Init.DestBurstLength      = 1U;
    s_hdma_i2c2_tx.Init.TransferAllocatedPort = DMA_SRC_ALLOCATED_PORT0 | DMA_DEST_ALLOCATED_PORT0;
    s_hdma_i2c2_tx.Init.TransferEventMode    = DMA_TCEM_BLOCK_TRANSFER;
    s_hdma_i2c2_tx.Init.Mode                 = DMA_NORMAL;

    if (HAL_DMA_Init(&s_hdma_i2c2_tx) != HAL_OK) {
        return false;
    }
    __HAL_LINKDMA(&s_hi2c2, hdmatx, s_hdma_i2c2_tx);

    /* 6. Configure GPDMA1 Channel 2 for I2C2 RX (I2C2->RXDR -> Memory) */
    s_hdma_i2c2_rx.Instance                  = GPDMA1_Channel2;
    s_hdma_i2c2_rx.Init.Request              = GPDMA1_REQUEST_I2C2_RX;
    s_hdma_i2c2_rx.Init.BlkHWRequest         = DMA_BREQ_SINGLE_BURST;
    s_hdma_i2c2_rx.Init.Direction            = DMA_PERIPH_TO_MEMORY;
    s_hdma_i2c2_rx.Init.SrcInc               = DMA_SINC_FIXED;
    s_hdma_i2c2_rx.Init.DestInc              = DMA_DINC_INCREMENTED;
    s_hdma_i2c2_rx.Init.SrcDataWidth         = DMA_SRC_DATAWIDTH_BYTE;
    s_hdma_i2c2_rx.Init.DestDataWidth        = DMA_DEST_DATAWIDTH_BYTE;
    s_hdma_i2c2_rx.Init.Priority             = DMA_LOW_PRIORITY_MID_WEIGHT;
    s_hdma_i2c2_rx.Init.SrcBurstLength       = 1U;
    s_hdma_i2c2_rx.Init.DestBurstLength      = 1U;
    s_hdma_i2c2_rx.Init.TransferAllocatedPort = DMA_SRC_ALLOCATED_PORT0 | DMA_DEST_ALLOCATED_PORT0;
    s_hdma_i2c2_rx.Init.TransferEventMode    = DMA_TCEM_BLOCK_TRANSFER;
    s_hdma_i2c2_rx.Init.Mode                 = DMA_NORMAL;

    if (HAL_DMA_Init(&s_hdma_i2c2_rx) != HAL_OK) {
        return false;
    }
    __HAL_LINKDMA(&s_hi2c2, hdmarx, s_hdma_i2c2_rx);

    /* 7. Initialize I2C2 peripheral in 7-bit Master mode with Analog Filter ON */
    s_hi2c2.Instance              = I2C2;
    s_hi2c2.Init.Timing           = i2c_speed_to_timing(speed);
    s_hi2c2.Init.OwnAddress1      = 0U;
    s_hi2c2.Init.AddressingMode   = I2C_ADDRESSINGMODE_7BIT;
    s_hi2c2.Init.DualAddressMode  = I2C_DUALADDRESS_DISABLE;
    s_hi2c2.Init.OwnAddress2      = 0U;
    s_hi2c2.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
    s_hi2c2.Init.GeneralCallMode  = I2C_GENERALCALL_DISABLE;
    s_hi2c2.Init.NoStretchMode    = I2C_NOSTRETCH_DISABLE;

    if (HAL_I2C_Init(&s_hi2c2) != HAL_OK) {
        return false;
    }
    if (HAL_I2CEx_ConfigAnalogFilter(&s_hi2c2, I2C_ANALOGFILTER_ENABLE) != HAL_OK) {
        return false;
    }
    if (HAL_I2CEx_ConfigDigitalFilter(&s_hi2c2, 0U) != HAL_OK) {
        return false;
    }

    /* 8. Enable NVIC interrupts at Priority 6 (FreeRTOS-safe, below Host I3C1/I2C1 = 5) */
    HAL_NVIC_SetPriority(I2C2_EV_IRQn, I2C2_NVIC_PRIORITY, 0U);
    HAL_NVIC_EnableIRQ(I2C2_EV_IRQn);
    HAL_NVIC_SetPriority(I2C2_ER_IRQn, I2C2_NVIC_PRIORITY, 0U);
    HAL_NVIC_EnableIRQ(I2C2_ER_IRQn);
    HAL_NVIC_SetPriority(GPDMA1_Channel1_IRQn, I2C2_NVIC_PRIORITY, 0U);
    HAL_NVIC_EnableIRQ(GPDMA1_Channel1_IRQn);
    HAL_NVIC_SetPriority(GPDMA1_Channel2_IRQn, I2C2_NVIC_PRIORITY, 0U);
    HAL_NVIC_EnableIRQ(GPDMA1_Channel2_IRQn);

    s_current_speed = speed;
    return true;
}

/******************************************************************************
* Function : i2c_recover_locked
* Arthur: Venom
* Purpose: Execute 9-clock GPIO bit-bang Bus Recovery + STOP + full I2C2 HW re-init
* parameter: void -> I2cStatus_t
* memo: Caller MUST already hold s_i2c_mutex (or be in single-threaded startup)
**********************************************************************************/
static I2cStatus_t i2c_recover_locked(void)
{
    GPIO_InitTypeDef gpio = {0};

    s_stats.recovery_count++;

    /* 1. Disable IRQs and tear down any wedged DMA / I2C2 hardware state */
    HAL_NVIC_DisableIRQ(I2C2_EV_IRQn);
    HAL_NVIC_DisableIRQ(I2C2_ER_IRQn);
    HAL_NVIC_DisableIRQ(GPDMA1_Channel1_IRQn);
    HAL_NVIC_DisableIRQ(GPDMA1_Channel2_IRQn);

    (void)HAL_DMA_Abort(&s_hdma_i2c2_tx);
    (void)HAL_DMA_Abort(&s_hdma_i2c2_rx);
    (void)HAL_I2C_DeInit(&s_hi2c2);

    /* Hard-reset I2C2 peripheral logic via RCC to clear any latched BUSY flag */
    __HAL_RCC_I2C2_FORCE_RESET();
    i2c_delay_us(5U);
    __HAL_RCC_I2C2_RELEASE_RESET();

    /* 2. Switch PB10 (SCL) & PB12 (SDA) to Open-Drain GPIO outputs, released HIGH */
    __HAL_RCC_GPIOB_CLK_ENABLE();
    HAL_GPIO_WritePin(I2C2_GPIO_PORT, I2C2_SCL_PIN | I2C2_SDA_PIN, GPIO_PIN_SET);

    gpio.Pin   = I2C2_SCL_PIN | I2C2_SDA_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_OD;
    gpio.Pull  = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(I2C2_GPIO_PORT, &gpio);
    i2c_delay_us(10U);

    /* 3. Clock up to 9 SCL pulses (~100 kHz, 5 us low / 5 us high) to flush any
     *    slave stuck mid-byte holding SDA low. Stop early once SDA releases HIGH. */
    for (uint32_t pulse = 0U; pulse < 9U; ++pulse) {
        if (HAL_GPIO_ReadPin(I2C2_GPIO_PORT, I2C2_SDA_PIN) == GPIO_PIN_SET) {
            break;
        }
        HAL_GPIO_WritePin(I2C2_GPIO_PORT, I2C2_SCL_PIN, GPIO_PIN_RESET);
        i2c_delay_us(5U);
        HAL_GPIO_WritePin(I2C2_GPIO_PORT, I2C2_SCL_PIN, GPIO_PIN_SET);
        i2c_delay_us(5U);
    }

    /* 4. Generate explicit STOP condition: SDA LOW -> SCL HIGH -> SDA HIGH */
    HAL_GPIO_WritePin(I2C2_GPIO_PORT, I2C2_SCL_PIN, GPIO_PIN_RESET);
    i2c_delay_us(5U);
    HAL_GPIO_WritePin(I2C2_GPIO_PORT, I2C2_SDA_PIN, GPIO_PIN_RESET);
    i2c_delay_us(5U);
    HAL_GPIO_WritePin(I2C2_GPIO_PORT, I2C2_SCL_PIN, GPIO_PIN_SET);
    i2c_delay_us(5U);
    HAL_GPIO_WritePin(I2C2_GPIO_PORT, I2C2_SDA_PIN, GPIO_PIN_SET);
    i2c_delay_us(10U);

    bool bus_idle = (HAL_GPIO_ReadPin(I2C2_GPIO_PORT, I2C2_SCL_PIN) == GPIO_PIN_SET) &&
                    (HAL_GPIO_ReadPin(I2C2_GPIO_PORT, I2C2_SDA_PIN) == GPIO_PIN_SET);

    /* 5. Re-initialize I2C2 + GPDMA1 + NVIC back to normal operational state */
    if (!i2c_hw_init(s_current_speed)) {
        return I2C_STATUS_ERROR;
    }

    return bus_idle ? I2C_STATUS_OK : I2C_STATUS_BUS_ERROR;
}

/******************************************************************************
* Function : i2c_check_common_args
* Arthur: Venom
* Purpose: Validate common I2C transfer parameters and runtime context
* parameter: uint8_t dev_addr_7bit, const void *data, size_t length, uint32_t timeout_ms -> I2cStatus_t
* memo: Rejects ISR context, 7-bit address > 0x7F, NULL data, length 0/>=UINT16_MAX, UINT32_MAX timeout
**********************************************************************************/
static I2cStatus_t i2c_check_common_args(uint8_t dev_addr_7bit, const void *data,
                                         size_t length, uint32_t timeout_ms)
{
    if (__get_IPSR() != 0U) {
        return I2C_STATUS_ERROR;
    }
    if ((dev_addr_7bit > 0x7FU) || (data == NULL) ||
        (length == 0U) || (length >= UINT16_MAX) ||
        (timeout_ms == UINT32_MAX)) {
        return I2C_STATUS_INVALID_ARG;
    }
    if (!s_initialized) {
        return I2C_STATUS_NOT_INITIALIZED;
    }
    return I2C_STATUS_OK;
}

/******************************************************************************
* Function : i2c_lock_bus
* Arthur: Venom
* Purpose: Acquire I2C2 bus mutex when RTOS scheduler is running
* parameter: uint32_t timeout_ms, bool *locked_out -> I2cStatus_t
* memo: No-op with *locked_out=false during pre-scheduler startup
**********************************************************************************/
static I2cStatus_t i2c_lock_bus(uint32_t timeout_ms, bool *locked_out)
{
    *locked_out = false;
    if (osKernelGetState() == osKernelRunning) {
        if (s_i2c_mutex == NULL) {
            return I2C_STATUS_NOT_INITIALIZED;
        }
        if (!PlatformMutex_Lock(s_i2c_mutex, timeout_ms)) {
            return I2C_STATUS_TIMEOUT;
        }
        *locked_out = true;
    }
    return I2C_STATUS_OK;
}

/******************************************************************************
* Function : i2c_unlock_bus
* Arthur: Venom
* Purpose: Release I2C2 bus mutex if previously acquired by i2c_lock_bus
* parameter: bool locked -> void
* memo: None
**********************************************************************************/
static void i2c_unlock_bus(bool locked)
{
    if (locked) {
        (void)PlatformMutex_Unlock(s_i2c_mutex);
    }
}

/******************************************************************************
* Function : i2c_wait_async_completion
* Arthur: Venom
* Purpose: Wait on completion semaphore after starting non-blocking I2C2 IT/DMA transfer
* parameter: uint32_t timeout_ms -> I2cStatus_t
* memo: Automatically triggers Bus Recovery on timeout or fatal bus/DMA fault
**********************************************************************************/
static I2cStatus_t i2c_wait_async_completion(uint32_t timeout_ms)
{
    osStatus_t os_st = osSemaphoreAcquire(s_xfer_sem, i2c_ms_to_ticks(timeout_ms));
    if (os_st != osOK) {
        s_stats.timeout_count++;
        s_last_hal_err = HAL_I2C_GetError(&s_hi2c2) | HAL_I2C_ERROR_TIMEOUT;
        (void)i2c_recover_locked();
        return I2C_STATUS_TIMEOUT;
    }

    I2cStatus_t result = s_xfer_status;
    if (result == I2C_STATUS_OK) {
        return I2C_STATUS_OK;
    }

    if (result == I2C_STATUS_NACK) {
        s_stats.nack_count++;
        /* On normal NACK, HAL generates STOP cleanly; only recover if peripheral stayed busy */
        if (HAL_I2C_GetState(&s_hi2c2) != HAL_I2C_STATE_READY) {
            (void)i2c_recover_locked();
        }
        return I2C_STATUS_NACK;
    }

    /* Bus error, arbitration loss, or DMA error -> auto-recover bus */
    s_stats.bus_err_count++;
    (void)i2c_recover_locked();
    return result;
}

/******************************************************************************
* Function : i2c_handle_sync_result
* Arthur: Venom
* Purpose: Update statistics and trigger recovery if needed after pre-scheduler blocking call
* parameter: HAL_StatusTypeDef hal_st, bool is_read -> I2cStatus_t
* memo: Used only before osKernelStart()
**********************************************************************************/
static I2cStatus_t i2c_handle_sync_result(HAL_StatusTypeDef hal_st, bool is_read)
{
    uint32_t hal_err = HAL_I2C_GetError(&s_hi2c2);
    s_last_hal_err   = hal_err;

    I2cStatus_t st = i2c_convert_hal_status(hal_st, hal_err);
    if (st == I2C_STATUS_OK) {
        if (is_read) {
            s_stats.rx_count++;
        } else {
            s_stats.tx_count++;
        }
        return I2C_STATUS_OK;
    }

    if (st == I2C_STATUS_NACK) {
        s_stats.nack_count++;
    } else if (st == I2C_STATUS_TIMEOUT) {
        s_stats.timeout_count++;
        (void)i2c_recover_locked();
    } else {
        s_stats.bus_err_count++;
        (void)i2c_recover_locked();
    }
    return st;
}

/* ==================== Public API Implementations ==================== */

/******************************************************************************
* Function : i2c_init
* Arthur: Venom
* Purpose: Initialize I2C2 Master (PB10/PB12), GPDMA1 Ch1/Ch2, NVIC, and RTOS sync primitives
* parameter: I2cSpeed_t speed -> bool (true on success)
* memo: Call once after osKernelInitialize() and before tasks access the bus
**********************************************************************************/
bool i2c_init(I2cSpeed_t speed)
{
    if (s_initialized) {
        return true;
    }

    /* Create FreeRTOS priority-inheritance Mutex & Binary Semaphore (max=1, init=0) */
    if (s_i2c_mutex == NULL) {
        s_i2c_mutex = PlatformMutex_Create("I2C2BusMutex");
        if (s_i2c_mutex == NULL) {
            return false;
        }
    }
    if (s_xfer_sem == NULL) {
        const osSemaphoreAttr_t sem_attr = { .name = "I2C2XferSem" };
        s_xfer_sem = osSemaphoreNew(1U, 0U, &sem_attr);
        if (s_xfer_sem == NULL) {
            return false;
        }
    }

    /* Check if SDA is held LOW by a slave that survived an MCU reset; recover first if needed */
    __HAL_RCC_GPIOB_CLK_ENABLE();
    if (!i2c_hw_init(speed)) {
        return false;
    }

    if (HAL_GPIO_ReadPin(I2C2_GPIO_PORT, I2C2_SDA_PIN) == GPIO_PIN_RESET) {
        (void)i2c_recover_locked();
    }

    s_initialized = true;
    return true;
}

/******************************************************************************
* Function : i2c_is_ready
* Arthur: Venom
* Purpose: Query whether I2C2 Master driver is initialized and HAL state is READY
* parameter: void -> bool
* memo: Ready-state query only; does not reserve the bus mutex
**********************************************************************************/
bool i2c_is_ready(void)
{
    return s_initialized && (HAL_I2C_GetState(&s_hi2c2) == HAL_I2C_STATE_READY);
}

/******************************************************************************
* Function : i2c_set_speed
* Arthur: Venom
* Purpose: Thread-safely reconfigure I2C2 Master SCL clock speed (100kHz/400kHz/1MHz)
* parameter: I2cSpeed_t speed -> I2cStatus_t
* memo: Acquires bus mutex before re-initializing TIMINGR
**********************************************************************************/
I2cStatus_t i2c_set_speed(I2cSpeed_t speed)
{
    if (__get_IPSR() != 0U) {
        return I2C_STATUS_ERROR;
    }
    if ((speed != I2C_SPEED_100KHZ) && (speed != I2C_SPEED_400KHZ) && (speed != I2C_SPEED_1MHZ)) {
        return I2C_STATUS_INVALID_ARG;
    }
    if (!s_initialized) {
        return I2C_STATUS_NOT_INITIALIZED;
    }

    bool locked = false;
    I2cStatus_t lock_st = i2c_lock_bus(I2C2_CTRL_LOCK_TIMEOUT_MS, &locked);
    if (lock_st != I2C_STATUS_OK) {
        return lock_st;
    }

    (void)HAL_I2C_DeInit(&s_hi2c2);
    bool ok = i2c_hw_init(speed);

    i2c_unlock_bus(locked);
    return ok ? I2C_STATUS_OK : I2C_STATUS_ERROR;
}

/******************************************************************************
* Function : i2c_is_device_ready
* Arthur: Venom
* Purpose: Probe whether a 7-bit I2C slave acknowledges on I2C2 bus
* parameter: uint8_t dev_addr_7bit, uint32_t trials, uint32_t timeout_ms -> I2cStatus_t
* memo: dev_addr_7bit is unshifted 7-bit address (0x08..0x77)
**********************************************************************************/
I2cStatus_t i2c_is_device_ready(uint8_t dev_addr_7bit, uint32_t trials, uint32_t timeout_ms)
{
    if (__get_IPSR() != 0U) {
        return I2C_STATUS_ERROR;
    }
    if ((dev_addr_7bit > 0x7FU) || (trials == 0U) || (timeout_ms == UINT32_MAX)) {
        return I2C_STATUS_INVALID_ARG;
    }
    if (!s_initialized) {
        return I2C_STATUS_NOT_INITIALIZED;
    }

    bool locked = false;
    I2cStatus_t lock_st = i2c_lock_bus(timeout_ms, &locked);
    if (lock_st != I2C_STATUS_OK) {
        return lock_st;
    }

    uint16_t addr8 = (uint16_t)((uint16_t)dev_addr_7bit << 1U);
    HAL_StatusTypeDef hal_st = HAL_I2C_IsDeviceReady(&s_hi2c2, addr8, trials, timeout_ms);
    uint32_t hal_err = HAL_I2C_GetError(&s_hi2c2);
    s_last_hal_err = hal_err;

    I2cStatus_t result = I2C_STATUS_OK;
    if (hal_st != HAL_OK) {
        if ((hal_err & HAL_I2C_ERROR_AF) != 0U) {
            result = I2C_STATUS_NACK;
        } else if (hal_st == HAL_TIMEOUT) {
            result = I2C_STATUS_TIMEOUT;
            /* Recover only if the bus lines actually look wedged */
            if ((HAL_GPIO_ReadPin(I2C2_GPIO_PORT, I2C2_SDA_PIN) == GPIO_PIN_RESET) ||
                (HAL_I2C_GetState(&s_hi2c2) != HAL_I2C_STATE_READY)) {
                (void)i2c_recover_locked();
            }
        } else {
            result = i2c_convert_hal_status(hal_st, hal_err);
        }
    }

    i2c_unlock_bus(locked);
    return result;
}

/******************************************************************************
* Function : i2c_write
* Arthur: Venom
* Purpose: Thread-safe raw I2C2 Master write transfer using IT (short) or GPDMA (burst)
* parameter: uint8_t dev_addr_7bit, const uint8_t *data, size_t length, uint32_t timeout_ms -> I2cStatus_t
* memo: Task/startup context only, not ISR; length 1..65534, finite timeout_ms (< UINT32_MAX)
**********************************************************************************/
I2cStatus_t i2c_write(uint8_t dev_addr_7bit, const uint8_t *data, size_t length, uint32_t timeout_ms)
{
    I2cStatus_t st = i2c_check_common_args(dev_addr_7bit, data, length, timeout_ms);
    if (st != I2C_STATUS_OK) {
        return st;
    }

    bool locked = false;
    st = i2c_lock_bus(timeout_ms, &locked);
    if (st != I2C_STATUS_OK) {
        return st;
    }

    uint16_t addr8 = (uint16_t)((uint16_t)dev_addr_7bit << 1U);
    HAL_StatusTypeDef hal_st;

    if (locked) {
        /* Drain any stale completion token before starting async transfer */
        while (osSemaphoreAcquire(s_xfer_sem, 0U) == osOK) {}
        s_xfer_status  = I2C_STATUS_BUSY;
        s_last_hal_err = HAL_I2C_ERROR_NONE;

        if (length >= PLATFORM_I2C_DMA_MIN_BYTES) {
            s_stats.dma_xfer_count++;
            hal_st = HAL_I2C_Master_Transmit_DMA(&s_hi2c2, addr8, (uint8_t *)data, (uint16_t)length);
        } else {
            s_stats.it_xfer_count++;
            hal_st = HAL_I2C_Master_Transmit_IT(&s_hi2c2, addr8, (uint8_t *)data, (uint16_t)length);
        }

        if (hal_st != HAL_OK) {
            s_last_hal_err = HAL_I2C_GetError(&s_hi2c2);
            st = i2c_convert_hal_status(hal_st, s_last_hal_err);
            if (hal_st == HAL_BUSY) {
                (void)i2c_recover_locked();
            }
        } else {
            st = i2c_wait_async_completion(timeout_ms);
            if (st == I2C_STATUS_OK) {
                s_stats.tx_count++;
            }
        }
    } else {
        hal_st = HAL_I2C_Master_Transmit(&s_hi2c2, addr8, (uint8_t *)data, (uint16_t)length, timeout_ms);
        st = i2c_handle_sync_result(hal_st, false);
    }

    i2c_unlock_bus(locked);
    return st;
}

/******************************************************************************
* Function : i2c_read
* Arthur: Venom
* Purpose: Thread-safe raw I2C2 Master read transfer using IT (short) or GPDMA (burst)
* parameter: uint8_t dev_addr_7bit, uint8_t *data, size_t length, uint32_t timeout_ms -> I2cStatus_t
* memo: Task/startup context only, not ISR; length 1..65534, finite timeout_ms (< UINT32_MAX)
**********************************************************************************/
I2cStatus_t i2c_read(uint8_t dev_addr_7bit, uint8_t *data, size_t length, uint32_t timeout_ms)
{
    I2cStatus_t st = i2c_check_common_args(dev_addr_7bit, data, length, timeout_ms);
    if (st != I2C_STATUS_OK) {
        return st;
    }

    bool locked = false;
    st = i2c_lock_bus(timeout_ms, &locked);
    if (st != I2C_STATUS_OK) {
        return st;
    }

    uint16_t addr8 = (uint16_t)((uint16_t)dev_addr_7bit << 1U);
    HAL_StatusTypeDef hal_st;

    if (locked) {
        while (osSemaphoreAcquire(s_xfer_sem, 0U) == osOK) {}
        s_xfer_status  = I2C_STATUS_BUSY;
        s_last_hal_err = HAL_I2C_ERROR_NONE;

        if (length >= PLATFORM_I2C_DMA_MIN_BYTES) {
            s_stats.dma_xfer_count++;
            hal_st = HAL_I2C_Master_Receive_DMA(&s_hi2c2, addr8, data, (uint16_t)length);
        } else {
            s_stats.it_xfer_count++;
            hal_st = HAL_I2C_Master_Receive_IT(&s_hi2c2, addr8, data, (uint16_t)length);
        }

        if (hal_st != HAL_OK) {
            s_last_hal_err = HAL_I2C_GetError(&s_hi2c2);
            st = i2c_convert_hal_status(hal_st, s_last_hal_err);
            if (hal_st == HAL_BUSY) {
                (void)i2c_recover_locked();
            }
        } else {
            st = i2c_wait_async_completion(timeout_ms);
            if (st == I2C_STATUS_OK) {
                s_stats.rx_count++;
            }
        }
    } else {
        hal_st = HAL_I2C_Master_Receive(&s_hi2c2, addr8, data, (uint16_t)length, timeout_ms);
        st = i2c_handle_sync_result(hal_st, true);
    }

    i2c_unlock_bus(locked);
    return st;
}

/******************************************************************************
* Function : i2c_mem_write
* Arthur: Venom
* Purpose: Thread-safe I2C2 register/memory write (8-bit or 16-bit internal address)
* parameter: uint8_t dev_addr_7bit, uint16_t reg_addr, I2cRegAddrSize_t addr_size, const uint8_t *data, size_t length, uint32_t timeout_ms -> I2cStatus_t
* memo: Ideal for Laser Driver and TEC controller register writes
**********************************************************************************/
I2cStatus_t i2c_mem_write(uint8_t dev_addr_7bit, uint16_t reg_addr, I2cRegAddrSize_t addr_size,
                          const uint8_t *data, size_t length, uint32_t timeout_ms)
{
    I2cStatus_t st = i2c_check_common_args(dev_addr_7bit, data, length, timeout_ms);
    if (st != I2C_STATUS_OK) {
        return st;
    }
    if ((addr_size != I2C_REG_ADDR_8BIT) && (addr_size != I2C_REG_ADDR_16BIT)) {
        return I2C_STATUS_INVALID_ARG;
    }

    bool locked = false;
    st = i2c_lock_bus(timeout_ms, &locked);
    if (st != I2C_STATUS_OK) {
        return st;
    }

    uint16_t addr8   = (uint16_t)((uint16_t)dev_addr_7bit << 1U);
    uint16_t mem_sz  = (addr_size == I2C_REG_ADDR_16BIT) ? I2C_MEMADD_SIZE_16BIT : I2C_MEMADD_SIZE_8BIT;
    HAL_StatusTypeDef hal_st;

    if (locked) {
        while (osSemaphoreAcquire(s_xfer_sem, 0U) == osOK) {}
        s_xfer_status  = I2C_STATUS_BUSY;
        s_last_hal_err = HAL_I2C_ERROR_NONE;

        if (length >= PLATFORM_I2C_DMA_MIN_BYTES) {
            s_stats.dma_xfer_count++;
            hal_st = HAL_I2C_Mem_Write_DMA(&s_hi2c2, addr8, reg_addr, mem_sz,
                                           (uint8_t *)data, (uint16_t)length);
        } else {
            s_stats.it_xfer_count++;
            hal_st = HAL_I2C_Mem_Write_IT(&s_hi2c2, addr8, reg_addr, mem_sz,
                                          (uint8_t *)data, (uint16_t)length);
        }

        if (hal_st != HAL_OK) {
            s_last_hal_err = HAL_I2C_GetError(&s_hi2c2);
            st = i2c_convert_hal_status(hal_st, s_last_hal_err);
            if (hal_st == HAL_BUSY) {
                (void)i2c_recover_locked();
            }
        } else {
            st = i2c_wait_async_completion(timeout_ms);
            if (st == I2C_STATUS_OK) {
                s_stats.tx_count++;
            }
        }
    } else {
        hal_st = HAL_I2C_Mem_Write(&s_hi2c2, addr8, reg_addr, mem_sz,
                                   (uint8_t *)data, (uint16_t)length, timeout_ms);
        st = i2c_handle_sync_result(hal_st, false);
    }

    i2c_unlock_bus(locked);
    return st;
}

/******************************************************************************
* Function : i2c_mem_read
* Arthur: Venom
* Purpose: Thread-safe I2C2 register/memory read with atomic Repeated Start
* parameter: uint8_t dev_addr_7bit, uint16_t reg_addr, I2cRegAddrSize_t addr_size, uint8_t *data, size_t length, uint32_t timeout_ms -> I2cStatus_t
* memo: Uses Repeated Start without intermediate STOP; ideal for Laser Driver and TEC reads
**********************************************************************************/
I2cStatus_t i2c_mem_read(uint8_t dev_addr_7bit, uint16_t reg_addr, I2cRegAddrSize_t addr_size,
                         uint8_t *data, size_t length, uint32_t timeout_ms)
{
    I2cStatus_t st = i2c_check_common_args(dev_addr_7bit, data, length, timeout_ms);
    if (st != I2C_STATUS_OK) {
        return st;
    }
    if ((addr_size != I2C_REG_ADDR_8BIT) && (addr_size != I2C_REG_ADDR_16BIT)) {
        return I2C_STATUS_INVALID_ARG;
    }

    bool locked = false;
    st = i2c_lock_bus(timeout_ms, &locked);
    if (st != I2C_STATUS_OK) {
        return st;
    }

    uint16_t addr8   = (uint16_t)((uint16_t)dev_addr_7bit << 1U);
    uint16_t mem_sz  = (addr_size == I2C_REG_ADDR_16BIT) ? I2C_MEMADD_SIZE_16BIT : I2C_MEMADD_SIZE_8BIT;
    HAL_StatusTypeDef hal_st;

    if (locked) {
        while (osSemaphoreAcquire(s_xfer_sem, 0U) == osOK) {}
        s_xfer_status  = I2C_STATUS_BUSY;
        s_last_hal_err = HAL_I2C_ERROR_NONE;

        if (length >= PLATFORM_I2C_DMA_MIN_BYTES) {
            s_stats.dma_xfer_count++;
            hal_st = HAL_I2C_Mem_Read_DMA(&s_hi2c2, addr8, reg_addr, mem_sz,
                                          data, (uint16_t)length);
        } else {
            s_stats.it_xfer_count++;
            hal_st = HAL_I2C_Mem_Read_IT(&s_hi2c2, addr8, reg_addr, mem_sz,
                                         data, (uint16_t)length);
        }

        if (hal_st != HAL_OK) {
            s_last_hal_err = HAL_I2C_GetError(&s_hi2c2);
            st = i2c_convert_hal_status(hal_st, s_last_hal_err);
            if (hal_st == HAL_BUSY) {
                (void)i2c_recover_locked();
            }
        } else {
            st = i2c_wait_async_completion(timeout_ms);
            if (st == I2C_STATUS_OK) {
                s_stats.rx_count++;
            }
        }
    } else {
        hal_st = HAL_I2C_Mem_Read(&s_hi2c2, addr8, reg_addr, mem_sz,
                                  data, (uint16_t)length, timeout_ms);
        st = i2c_handle_sync_result(hal_st, true);
    }

    i2c_unlock_bus(locked);
    return st;
}

/******************************************************************************
* Function : i2c_bus_recover
* Arthur: Venom
* Purpose: Perform 9-clock GPIO SCL bit-bang Bus Recovery + STOP and re-init I2C2 hardware
* parameter: void -> I2cStatus_t
* memo: Safely releases slaves holding SDA low after mid-frame reset or noise glitch
**********************************************************************************/
I2cStatus_t i2c_bus_recover(void)
{
    if (__get_IPSR() != 0U) {
        return I2C_STATUS_ERROR;
    }
    if (!s_initialized) {
        return I2C_STATUS_NOT_INITIALIZED;
    }

    bool locked = false;
    I2cStatus_t st = i2c_lock_bus(I2C2_CTRL_LOCK_TIMEOUT_MS, &locked);
    if (st != I2C_STATUS_OK) {
        return st;
    }

    st = i2c_recover_locked();
    i2c_unlock_bus(locked);
    return st;
}

/******************************************************************************
* Function : i2c_get_stats
* Arthur: Venom
* Purpose: Retrieve I2C2 transfer counters, error statistics, and live SCL/SDA line levels
* parameter: I2cStats_t *stats -> bool (true on success)
* memo: None
**********************************************************************************/
bool i2c_get_stats(I2cStats_t *stats)
{
    if (stats == NULL) {
        return false;
    }

    stats->tx_count       = s_stats.tx_count;
    stats->rx_count       = s_stats.rx_count;
    stats->dma_xfer_count = s_stats.dma_xfer_count;
    stats->it_xfer_count  = s_stats.it_xfer_count;
    stats->nack_count     = s_stats.nack_count;
    stats->timeout_count  = s_stats.timeout_count;
    stats->bus_err_count  = s_stats.bus_err_count;
    stats->recovery_count = s_stats.recovery_count;
    stats->last_hal_error = s_last_hal_err;
    stats->speed          = s_current_speed;
    stats->scl_high       = (HAL_GPIO_ReadPin(I2C2_GPIO_PORT, I2C2_SCL_PIN) == GPIO_PIN_SET);
    stats->sda_high       = (HAL_GPIO_ReadPin(I2C2_GPIO_PORT, I2C2_SDA_PIN) == GPIO_PIN_SET);
    stats->initialized    = s_initialized;
    return true;
}

/******************************************************************************
* Function : i2c_status_to_str
* Arthur: Venom
* Purpose: Convert I2cStatus_t enum code to human-readable string for CLI/logging
* parameter: I2cStatus_t status -> const char *
* memo: None
**********************************************************************************/
const char *i2c_status_to_str(I2cStatus_t status)
{
    switch (status) {
    case I2C_STATUS_OK:              return "OK";
    case I2C_STATUS_INVALID_ARG:     return "INVALID_ARG";
    case I2C_STATUS_NOT_INITIALIZED: return "NOT_INITIALIZED";
    case I2C_STATUS_BUSY:            return "BUSY";
    case I2C_STATUS_NACK:            return "NACK";
    case I2C_STATUS_ARB_LOST:        return "ARB_LOST";
    case I2C_STATUS_BUS_ERROR:       return "BUS_ERROR";
    case I2C_STATUS_TIMEOUT:         return "TIMEOUT";
    default:                         return "ERROR";
    }
}

/* ==================== IRQ Handlers & HAL Completion Callbacks ==================== */

/******************************************************************************
* Function : platform_i2c2_ev_irq_handler
* Arthur: Venom
* Purpose: Dispatch I2C2 Event interrupt to STM32 HAL I2C handler
* parameter: void -> void
* memo: Called from I2C2_EV_IRQHandler in stm32h5xx_it.c
**********************************************************************************/
void platform_i2c2_ev_irq_handler(void)
{
    HAL_I2C_EV_IRQHandler(&s_hi2c2);
}

/******************************************************************************
* Function : platform_i2c2_er_irq_handler
* Arthur: Venom
* Purpose: Dispatch I2C2 Error interrupt to STM32 HAL I2C handler
* parameter: void -> void
* memo: Called from I2C2_ER_IRQHandler in stm32h5xx_it.c
**********************************************************************************/
void platform_i2c2_er_irq_handler(void)
{
    HAL_I2C_ER_IRQHandler(&s_hi2c2);
}

/******************************************************************************
* Function : platform_i2c2_tx_dma_irq_handler
* Arthur: Venom
* Purpose: Dispatch GPDMA1 Channel 1 interrupt for I2C2 TX DMA
* parameter: void -> void
* memo: Called from GPDMA1_Channel1_IRQHandler in stm32h5xx_it.c
**********************************************************************************/
void platform_i2c2_tx_dma_irq_handler(void)
{
    HAL_DMA_IRQHandler(&s_hdma_i2c2_tx);
}

/******************************************************************************
* Function : platform_i2c2_rx_dma_irq_handler
* Arthur: Venom
* Purpose: Dispatch GPDMA1 Channel 2 interrupt for I2C2 RX DMA
* parameter: void -> void
* memo: Called from GPDMA1_Channel2_IRQHandler in stm32h5xx_it.c
**********************************************************************************/
void platform_i2c2_rx_dma_irq_handler(void)
{
    HAL_DMA_IRQHandler(&s_hdma_i2c2_rx);
}

/******************************************************************************
* Function : i2c_signal_complete_isr
* Arthur: Venom
* Purpose: Record transfer outcome and wake waiting task from I2C2 HAL ISR callback
* parameter: I2cStatus_t status, uint32_t hal_err -> void
* memo: Safe from IRQ priority 6 (>= configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY)
**********************************************************************************/
static void i2c_signal_complete_isr(I2cStatus_t status, uint32_t hal_err)
{
    s_xfer_status  = status;
    s_last_hal_err = hal_err;
    if (s_xfer_sem != NULL) {
        (void)osSemaphoreRelease(s_xfer_sem);
    }
}

/******************************************************************************
* Function : HAL_I2C_MasterTxCpltCallback
* Arthur: Venom
* Purpose: HAL callback on I2C2 raw master transmit completion (IT or DMA)
* parameter: I2C_HandleTypeDef *hi2c -> void
* memo: Guarded strictly for I2C2 instance
**********************************************************************************/
void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C2) {
        i2c_signal_complete_isr(I2C_STATUS_OK, HAL_I2C_ERROR_NONE);
    }
}

/******************************************************************************
* Function : HAL_I2C_MasterRxCpltCallback
* Arthur: Venom
* Purpose: HAL callback on I2C2 raw master receive completion (IT or DMA)
* parameter: I2C_HandleTypeDef *hi2c -> void
* memo: Guarded strictly for I2C2 instance
**********************************************************************************/
void HAL_I2C_MasterRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C2) {
        i2c_signal_complete_isr(I2C_STATUS_OK, HAL_I2C_ERROR_NONE);
    }
}

/******************************************************************************
* Function : HAL_I2C_MemTxCpltCallback
* Arthur: Venom
* Purpose: HAL callback on I2C2 memory/register write completion (IT or DMA)
* parameter: I2C_HandleTypeDef *hi2c -> void
* memo: Guarded strictly for I2C2 instance
**********************************************************************************/
void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C2) {
        i2c_signal_complete_isr(I2C_STATUS_OK, HAL_I2C_ERROR_NONE);
    }
}

/******************************************************************************
* Function : HAL_I2C_MemRxCpltCallback
* Arthur: Venom
* Purpose: HAL callback on I2C2 memory/register read completion (IT or DMA)
* parameter: I2C_HandleTypeDef *hi2c -> void
* memo: Guarded strictly for I2C2 instance
**********************************************************************************/
void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C2) {
        i2c_signal_complete_isr(I2C_STATUS_OK, HAL_I2C_ERROR_NONE);
    }
}

/******************************************************************************
* Function : HAL_I2C_ErrorCallback
* Arthur: Venom
* Purpose: HAL callback on I2C2 NACK, bus error, arbitration loss, or DMA fault
* parameter: I2C_HandleTypeDef *hi2c -> void
* memo: Guarded strictly for I2C2 instance
**********************************************************************************/
void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C2) {
        uint32_t err = HAL_I2C_GetError(hi2c);
        i2c_signal_complete_isr(i2c_hal_error_to_status(err), err);
    }
}
