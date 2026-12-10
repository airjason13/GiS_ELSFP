/**
  ******************************************************************************
  * @file    bsp_mode_switch.c
  * @brief   Dynamic Hardware Pin & Peripheral Mode Switcher (I3C1 <-> I2C1)
  *          Switches STM32H533 PB6 (SCL) and PB7 (SDA) between:
  *            - GPIO_AF3_I3C1 (Push-Pull, 3.0MHz SDR GPDMA, pure ENTDAA)
  *            - GPIO_AF4_I2C1 (Open-Drain, 400kHz Slave Addr 0x50)
  ******************************************************************************
  */
#include "bsp_mode_switch.h"
#include "bsp_i3c_gpdma.h"
#include "bsp_i2c_slave.h"
#include "app_events.h"
#include "platform_log.h"
#include "cmsis_os2.h"

static volatile bus_mode_t s_current_mode = BUS_MODE_I3C;
static volatile bool s_switch_to_i2c_pending = false;
static volatile bool s_switch_to_i3c_pending = false;

/******************************************************************************
* Function : bsp_wait_bus_free
* Arthur: Venom
* Purpose: Wait briefly (up to 2ms) for PB6 (SCL) and PB7 (SDA) to both idle HIGH
* parameter: void -> void
* memo: Prevents mid-frame GPIO AF flipping during active bus clocks; bounded loop
*       guards against frozen HAL_GetTick() before osKernelStart() (BASEPRI masked)
**********************************************************************************/
static void bsp_wait_bus_free(void) {
    uint32_t start = HAL_GetTick();
    /* Before osKernelStart(), MX_FREERTOS_Init() leaves BASEPRI masked at priority 5,
     * which blocks TIM7 (priority 15) so HAL_GetTick() cannot advance. Keep a finite
     * cycle guard so boot never hangs when PB6/PB7 are unplugged or held low by an
     * unpowered host. */
    uint32_t max_loops = SystemCoreClock / 2000U;
    while (((GPIOB->IDR & (GPIO_PIN_6 | GPIO_PIN_7)) != (GPIO_PIN_6 | GPIO_PIN_7)) &&
           ((HAL_GetTick() - start) < 2U) &&
           (max_loops-- > 0U)) {
        __NOP();
    }
}

/******************************************************************************
* Function : bsp_mode_switch_init
* Arthur: Venom
* Purpose: Initialize mode switcher and start in initial_mode
* parameter: bus_mode_t initial_mode -> void
* memo: None
**********************************************************************************/
void bsp_mode_switch_init(bus_mode_t initial_mode) {
    if (initial_mode == BUS_MODE_I2C) {
        bsp_mode_switch_to_i2c();
    } else {
        bsp_mode_switch_to_i3c();
    }
}

/******************************************************************************
* Function : bsp_mode_switch_to_i2c
* Arthur: Venom
* Purpose: Immediately switch PB6/PB7 hardware to I2C1 Slave (0x50)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_mode_switch_to_i2c(void) {
    /* 0. Avoid flipping GPIO AF mid-frame while SCL/SDA are actively toggling */
    bsp_wait_bus_free();

    /* 1. Stop I3C1 if active (IRQs disabled) */
    bsp_i3c_gpdma_stop();

    /* Clear pending switch flags BEFORE enabling I2C1 IRQs so an early 0x7E
     * snoop arriving during init/logging can never be wiped out. */
    s_current_mode = BUS_MODE_I2C;
    s_switch_to_i2c_pending = false;
    s_switch_to_i3c_pending = false;

    /* 2. Configure PB6 & PB7 for I2C1 (AF4, Open-Drain, Pull-up) */
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = GPIO_PIN_6 | GPIO_PIN_7;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_OD;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* 3. Start I2C1 Slave */
    bsp_i2c_slave_init();

    /* Compact log (< 1ms @ 115200bps) so HostMgmtTask stays responsive to rapid handovers */
    debug_printf("[BUS] I2C\r\n");
}

/******************************************************************************
* Function : bsp_mode_switch_to_i3c
* Arthur: Venom
* Purpose: Immediately switch PB6/PB7 hardware to I3C1 Target (LISTEN Mode)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_mode_switch_to_i3c(void) {
    /* 0. Avoid flipping GPIO AF mid-frame while Host ENTDAA is still clocking */
    bsp_wait_bus_free();

    /* 1. Stop I2C1 if active (IRQs disabled) */
    bsp_i2c_slave_stop();

    /* Clear pending switch flags BEFORE enabling I3C1 IRQs so an immediate
     * RSTDAA arriving right after handover can never be lost. */
    s_current_mode = BUS_MODE_I3C;
    s_switch_to_i2c_pending = false;
    s_switch_to_i3c_pending = false;

    /* 2. Configure PB6 & PB7 for I3C1 (AF3, Push-Pull, Pull-up) */
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = GPIO_PIN_6 | GPIO_PIN_7;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF3_I3C1;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* Disable 50ns Analog Noise Filter on shared PB6/PB7 I/O pads */
    __HAL_RCC_I2C1_CLK_ENABLE();
    I2C1->CR1 |= I2C_CR1_ANFOFF;

    /* 3. Reset and arm I3C1 Target in pure ENTDAA LISTEN state (DEVR0.DAVAL = 0) */
    bsp_i3c_gpdma_reset();
    HAL_NVIC_EnableIRQ(I3C1_EV_IRQn);
    HAL_NVIC_EnableIRQ(I3C1_ER_IRQn);

    /* Compact log (< 1ms @ 115200bps) so HostMgmtTask stays responsive to rapid handovers */
    debug_printf("[BUS] I3C\r\n");
}

/******************************************************************************
* Function : bsp_mode_switch_request_i2c
* Arthur: Venom
* Purpose: Asynchronously request switch to I2C (callable from I3C RSTDAA ISR)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_mode_switch_request_i2c(void) {
    s_switch_to_i2c_pending = true;
    /* Notify whenever scheduler has started: osKernelLocked (vTaskSuspendAll)
     * is safe for xTaskNotifyFromISR and queues wakeup on xPendingReadyList. */
    const osKernelState_t st = osKernelGetState();
    if ((st == osKernelRunning) || (st == osKernelLocked)) {
        (void)AppEvents_Notify(APP_TASK_HOST, HOST_EVT_MODE_SWITCH);
    }
}

/******************************************************************************
* Function : bsp_mode_switch_request_i3c
* Arthur: Venom
* Purpose: Asynchronously request switch to I3C (callable from I2C 0x7E snoop ISR)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_mode_switch_request_i3c(void) {
    s_switch_to_i3c_pending = true;
    /* Notify whenever scheduler has started: osKernelLocked (vTaskSuspendAll)
     * is safe for xTaskNotifyFromISR and queues wakeup on xPendingReadyList. */
    const osKernelState_t st = osKernelGetState();
    if ((st == osKernelRunning) || (st == osKernelLocked)) {
        (void)AppEvents_Notify(APP_TASK_HOST, HOST_EVT_MODE_SWITCH);
    }
}

/******************************************************************************
* Function : bsp_mode_switch_has_pending
* Arthur: Venom
* Purpose: Check whether a deferred I2C/I3C mode switch request is currently pending
* parameter: void -> bool (true if switch pending)
* memo: Used by HostMgmtTask to avoid sleeping with an unhandled handover request
**********************************************************************************/
bool bsp_mode_switch_has_pending(void) {
    return s_switch_to_i2c_pending || s_switch_to_i3c_pending;
}

/******************************************************************************
* Function : bsp_mode_switch_get_current_mode
* Arthur: Venom
* Purpose: Get currently active bus mode (BUS_MODE_I3C or BUS_MODE_I2C)
* parameter: void -> bus_mode_t
* memo: None
**********************************************************************************/
bus_mode_t bsp_mode_switch_get_current_mode(void) {
    return s_current_mode;
}

/******************************************************************************
* Function : bsp_mode_switch_process
* Arthur: Venom
* Purpose: Main loop state machine processing for deferred ISR mode switch requests
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_mode_switch_process(void) {
    if (s_switch_to_i2c_pending) {
        s_switch_to_i2c_pending = false;
        bsp_mode_switch_to_i2c();
    } else if (s_switch_to_i3c_pending) {
        s_switch_to_i3c_pending = false;
        bsp_mode_switch_to_i3c();
    }
}
