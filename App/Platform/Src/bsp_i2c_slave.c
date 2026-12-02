/**
  ******************************************************************************
  * @file    bsp_i2c_slave.c
  * @brief   BSP I2C Slave Interface for STM32H533
  *          Listens on PB6 (SCL) / PB7 (SDA) at standard CMIS 0x50 7-bit address.
  *          Provides seamless access to shared CMIS 5.4 Shadow Memory.
  ******************************************************************************
  */
#include "bsp_i2c_slave.h"
#include "bsp_mode_switch.h"
#include "app_events.h"
#include "platform_log.h"
#include <string.h>

static I2C_HandleTypeDef s_hi2c1;

/* Internal transfer state */
static volatile uint8_t  s_current_reg = 0x00;
static volatile uint8_t  s_write_start_reg = 0x00;
static volatile uint16_t s_write_len = 0;
static volatile bool     s_is_first_byte = true;
static volatile bool     s_i3c_snoop_active = false;

/* Statistics counters */
static volatile uint32_t s_rx_bytes_total = 0;
static volatile uint32_t s_tx_bytes_total = 0;

/******************************************************************************
* Function : bsp_i2c_slave_init
* Arthur: Venom
* Purpose: Initialize and start I2C1 peripheral in Slave mode at address 0x50 on PB6/PB7
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i2c_slave_init(void) {
    /* 1. Clocks */
    __HAL_RCC_I2C1_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    /* Disable 50ns Analog Noise Filter on shared PB6/PB7 I/O pads */
    I2C1->CR1 |= I2C_CR1_ANFOFF;

    /* 2. GPIO Configuration: PB6 (SCL), PB7 (SDA) */
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = I2C1_SCL_PIN | I2C1_SDA_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_OD;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = I2C1_GPIO_AF;
    HAL_GPIO_Init(I2C1_GPIO_PORT, &GPIO_InitStruct);

    /* 3. I2C1 Slave Configuration */
    s_hi2c1.Instance = I2C1;
    /* Timing value for 250MHz PCLK1 clock (Standard 100k / Fast 400k compatible) */
    s_hi2c1.Init.Timing = 0x30909DEC;
    s_hi2c1.Init.OwnAddress1 = (I2C1_SLAVE_ADDRESS_7BIT << 1);
    s_hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    s_hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_ENABLE;
    s_hi2c1.Init.OwnAddress2 = (I2C1_SLAVE_ADDRESS_I3C_SNOOP_7BIT << 1);
    s_hi2c1.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
    s_hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    s_hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;

    HAL_I2C_Init(&s_hi2c1);

    /* 4. Enable LL Interrupts for Address, RX, TX, STOP, and Error */
    LL_I2C_EnableIT_ADDR(I2C1);
    LL_I2C_EnableIT_RX(I2C1);
    LL_I2C_EnableIT_TX(I2C1);
    LL_I2C_EnableIT_STOP(I2C1);
    LL_I2C_EnableIT_NACK(I2C1);
    LL_I2C_EnableIT_ERR(I2C1);

    /* 5. NVIC Configuration:
     * NOTE: Priority must be >= configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY (5)
     * so that ISR callbacks can safely invoke FreeRTOS API functions (e.g., queues, notifications). */
    HAL_NVIC_SetPriority(I2C1_EV_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(I2C1_EV_IRQn);
    HAL_NVIC_SetPriority(I2C1_ER_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(I2C1_ER_IRQn);

    s_current_reg = 0x00;
    s_write_len = 0;
    s_is_first_byte = true;
    s_i3c_snoop_active = false;
}

/******************************************************************************
* Function : bsp_i2c_slave_stop
* Arthur: Venom
* Purpose: Disable I2C1 peripheral and interrupts before handoff to I3C1
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i2c_slave_stop(void) {
    HAL_NVIC_DisableIRQ(I2C1_EV_IRQn);
    HAL_NVIC_DisableIRQ(I2C1_ER_IRQn);
    LL_I2C_Disable(I2C1);
    s_i3c_snoop_active = false;
}

/******************************************************************************
* Function : bsp_i2c_slave_ev_irq_handler
* Arthur: Venom
* Purpose: I2C1 Event Interrupt Service Routine for address matching, RX/TX, and STOP events
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i2c_slave_ev_irq_handler(void) {
    uint8_t *shadow = cmis_regmap_get_shadow_window();

    /* 1. Address Match Event */
    if (LL_I2C_IsActiveFlag_ADDR(I2C1)) {
        uint32_t matched_addr = LL_I2C_GetAddressMatchCode(I2C1) >> 1;

        if (matched_addr == I2C1_SLAVE_ADDRESS_I3C_SNOOP_7BIT) {
            /* I3C Broadcast 0x7E detected on bus!
             * Keep RXNE/STOP interrupts enabled so trailing CCC/payload bytes are
             * drained immediately (zero SCL clock-stretch, zero CMIS pollution).
             * Defer bsp_mode_switch_request_i3c() until STOPF (or BERR) so PB6/PB7
             * never flips AF4->AF3 mid-frame during Host ENTDAA. */
            s_i3c_snoop_active = true;
            SET_BIT(I2C1->ISR, I2C_ISR_TXE);
            LL_I2C_ClearFlag_ADDR(I2C1);
            s_is_first_byte = true;
            s_write_len = 0;
            return;
        }

        if (s_i3c_snoop_active) {
            /* New address match (e.g., 0x50) while snoop flag was set: clear snoop if 0x50 */
            s_i3c_snoop_active = false;
        }

        uint32_t dir = LL_I2C_GetTransferDirection(I2C1);

        if (dir == LL_I2C_DIRECTION_WRITE) {
            /* Master Write: Flush TX buffer & Expect Register Address first */
            SET_BIT(I2C1->ISR, I2C_ISR_TXE);
            LL_I2C_ClearFlag_ADDR(I2C1);
            s_is_first_byte = true;
            s_write_len = 0;
        } else {
            /* Master Read: Flush TX buffer, Preload first byte, then Clear ADDR to begin transmission */
            SET_BIT(I2C1->ISR, I2C_ISR_TXE);
            LL_I2C_TransmitData8(I2C1, shadow[s_current_reg]);
            s_current_reg = (s_current_reg + 1) & 0xFF;
            s_tx_bytes_total++;
            LL_I2C_ClearFlag_ADDR(I2C1);
        }
    }

    if (s_i3c_snoop_active) {
        if (LL_I2C_IsActiveFlag_RXNE(I2C1)) {
            (void)LL_I2C_ReceiveData8(I2C1);
        }
        if (LL_I2C_IsActiveFlag_TXIS(I2C1)) {
            LL_I2C_TransmitData8(I2C1, 0xFFU);
        }
        if (LL_I2C_IsActiveFlag_NACK(I2C1)) {
            LL_I2C_ClearFlag_NACK(I2C1);
        }
        if (LL_I2C_IsActiveFlag_STOP(I2C1)) {
            LL_I2C_ClearFlag_STOP(I2C1);
            s_i3c_snoop_active = false;
            /* Bus is now free at STOP boundary: request handover to I3C1 */
            bsp_mode_switch_request_i3c();
        }
        SET_BIT(I2C1->ISR, I2C_ISR_TXE);
        return;
    }

    /* 2. TX Buffer Empty (Next byte for Master Read) */
    if (LL_I2C_IsActiveFlag_TXIS(I2C1)) {
        LL_I2C_TransmitData8(I2C1, shadow[s_current_reg]);
        s_current_reg = (s_current_reg + 1) & 0xFF;
        s_tx_bytes_total++;
    }

    /* 3. RX Buffer Not Empty (Master Write data byte) */
    if (LL_I2C_IsActiveFlag_RXNE(I2C1)) {
        uint8_t byte = LL_I2C_ReceiveData8(I2C1);
        s_rx_bytes_total++;

        if (s_is_first_byte) {
            s_current_reg = byte;
            s_write_start_reg = byte;
            s_is_first_byte = false;
        } else {
            shadow[s_current_reg] = byte;
            s_current_reg = (s_current_reg + 1) & 0xFF;
            s_write_len++;
        }
    }

    /* 4. NACK Flag (Master finished reading and acknowledged end of burst) */
    if (LL_I2C_IsActiveFlag_NACK(I2C1)) {
        LL_I2C_ClearFlag_NACK(I2C1);
        SET_BIT(I2C1->ISR, I2C_ISR_TXE);
    }

    /* 5. STOP Flag (End of Write or Read Transfer) */
    if (LL_I2C_IsActiveFlag_STOP(I2C1)) {
        LL_I2C_ClearFlag_STOP(I2C1);
        SET_BIT(I2C1->ISR, I2C_ISR_TXE);

        /* If bytes were written by Master, commit to CMIS shadow persistence */
        if (s_write_len > 0) {
            cmis_regmap_commit_write(s_write_start_reg, s_write_len);

            /* Notify Host Management Task of I2C bus write event */
            AppEvents_Notify(APP_TASK_HOST, HOST_EVT_BUS_WRITE);
            s_write_len = 0;
        }
    }
}

/******************************************************************************
* Function : bsp_i2c_slave_er_irq_handler
* Arthur: Venom
* Purpose: I2C1 Error Interrupt Service Routine for bus error and arbitration loss handling
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i2c_slave_er_irq_handler(void) {
    bool bus_err = false;
    if (LL_I2C_IsActiveFlag_BERR(I2C1)) {
        LL_I2C_ClearFlag_BERR(I2C1);
        bus_err = true;
    }
    if (LL_I2C_IsActiveFlag_ARLO(I2C1)) {
        LL_I2C_ClearFlag_ARLO(I2C1);
        bus_err = true;
    }
    if (LL_I2C_IsActiveFlag_OVR(I2C1)) {
        LL_I2C_ClearFlag_OVR(I2C1);
    }
    if (LL_I2C_IsActiveFlag_RXNE(I2C1)) {
        (void)LL_I2C_ReceiveData8(I2C1);
    }
    SET_BIT(I2C1->ISR, I2C_ISR_TXE);

    /* If I3C Push-Pull framing after 0x7E caused BERR/ARLO instead of STOPF,
     * still trigger the deferred handover to I3C1 cleanly. */
    if (bus_err && s_i3c_snoop_active) {
        s_i3c_snoop_active = false;
        bsp_mode_switch_request_i3c();
    }
}

/******************************************************************************
* Function : bsp_i2c_slave_get_rx_count
* Arthur: Venom
* Purpose: Get total bytes received from I2C Host
* parameter: void -> uint32_t
* memo: None
**********************************************************************************/
uint32_t bsp_i2c_slave_get_rx_count(void) {
    return s_rx_bytes_total;
}

/******************************************************************************
* Function : bsp_i2c_slave_get_tx_count
* Arthur: Venom
* Purpose: Get total bytes transmitted to I2C Host
* parameter: void -> uint32_t
* memo: None
**********************************************************************************/
uint32_t bsp_i2c_slave_get_tx_count(void) {
    return s_tx_bytes_total;
}
