/**
  ******************************************************************************
  * @file    bsp_i3c_gpdma.c
  * @brief   BSP I3C Target with GPDMA & CMIS 5.4 Shadow Memory Implementation
  ******************************************************************************
  */
#include "bsp_i3c_gpdma.h"
#include "bsp_mode_switch.h"
#include "app_events.h"
#include <string.h>
#include <stdio.h>

I3C_HandleTypeDef hi3c1;
DMA_HandleTypeDef hdma_i3c1_tx;

/* State & Bus Info */
static volatile bool s_da_assigned = false;
static volatile uint8_t s_dynamic_address = 0;
static volatile uint32_t s_entdaa_count = 0;
static volatile uint32_t s_rstdaa_count = 0;
static volatile uint32_t s_pending_events = 0;
static volatile uint32_t s_last_error = 0;

/* Current Register Pointer & Transfer Tracking */
static volatile uint8_t s_current_reg = 0x00;
static uint8_t s_rx_raw_buf[256];
static volatile uint16_t s_rx_count = 0;

/* Diagnostics / Reporting */
static volatile bool s_read_event_flag = false;
static volatile uint8_t s_last_read_reg = 0;
static volatile uint16_t s_last_read_len = 0;

static volatile bool s_write_event_flag = false;
static volatile uint8_t s_last_write_reg = 0;
static volatile uint16_t s_last_write_len = 0;
static uint8_t s_last_write_data[128];

#define I3C_TARGET_ACTIVE_ITS (I3C_IER_RXFNEIE | I3C_IER_FCIE | I3C_IER_ERRIE | \
                               I3C_IER_DAUPDIE | I3C_IER_RSTIE | I3C_IER_STAIE | \
                               I3C_IER_GETIE   | I3C_IER_IBIENDIE)

/* GPIO Pin Definitions */
#define I3C1_SCL_PIN                 GPIO_PIN_6
#define I3C1_SDA_PIN                 GPIO_PIN_7
#define I3C1_GPIO_PORT               GPIOB
#define I3C1_GPIO_AF                 GPIO_AF3_I3C1

/******************************************************************************
* Function : bsp_i3c_gpdma_hw_init
* Arthur: Venom
* Purpose: Initialize I3C1 GPIOs, GPDMA1 Channel 0, and core peripheral parameters
* parameter: void -> void
* memo: None
**********************************************************************************/
static void bsp_i3c_gpdma_hw_init(void) {
    /* 1. Clocks */
    __HAL_RCC_I3C1_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPDMA1_CLK_ENABLE();

    /* Disable 50ns Analog Noise Filter on shared PB6/PB7 I/O pads */
    __HAL_RCC_I2C1_CLK_ENABLE();
    I2C1->CR1 |= I2C_CR1_ANFOFF;

    /* 2. GPIOs: PB6 (SCL), PB7 (SDA) */
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = I3C1_SCL_PIN | I3C1_SDA_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = I3C1_GPIO_AF;
    HAL_GPIO_Init(I3C1_GPIO_PORT, &GPIO_InitStruct);

    /* 3. GPDMA1 Channel 0 for I3C1 TX */
    hdma_i3c1_tx.Instance = GPDMA1_Channel0;
    hdma_i3c1_tx.Init.Request = GPDMA1_REQUEST_I3C1_TX;
    hdma_i3c1_tx.Init.BlkHWRequest = DMA_BREQ_SINGLE_BURST;
    hdma_i3c1_tx.Init.Direction = DMA_MEMORY_TO_PERIPH;
    hdma_i3c1_tx.Init.SrcInc = DMA_SINC_INCREMENTED;
    hdma_i3c1_tx.Init.DestInc = DMA_DINC_FIXED;
    hdma_i3c1_tx.Init.SrcDataWidth = DMA_SRC_DATAWIDTH_BYTE;
    hdma_i3c1_tx.Init.DestDataWidth = DMA_DEST_DATAWIDTH_BYTE;
    hdma_i3c1_tx.Init.Priority = DMA_HIGH_PRIORITY;
    hdma_i3c1_tx.Init.SrcBurstLength = 1;
    hdma_i3c1_tx.Init.DestBurstLength = 1;
    hdma_i3c1_tx.Init.TransferAllocatedPort = DMA_SRC_ALLOCATED_PORT0 | DMA_DEST_ALLOCATED_PORT0;
    hdma_i3c1_tx.Init.TransferEventMode = DMA_TCEM_BLOCK_TRANSFER;
    hdma_i3c1_tx.Init.Mode = DMA_NORMAL;

    HAL_DMA_Init(&hdma_i3c1_tx);
    __HAL_LINKDMA(&hi3c1, hdmatx, hdma_i3c1_tx);

    /* 4. I3C1 Instance */
    hi3c1.Instance = I3C1;
    hi3c1.Mode = HAL_I3C_MODE_TARGET;
    hi3c1.Init.TgtBusCharacteristic.BusAvailableDuration = 50;

    HAL_I3C_Init(&hi3c1);

    /* 5. Target Parameters */
    I3C_TgtConfTypeDef tgtConfig = {0};
    tgtConfig.Identifier = I3C1_STATIC_ADDR;
    tgtConfig.MIPIIdentifier = 0x01;
    tgtConfig.CtrlRoleRequest = DISABLE;
    tgtConfig.HotJoinRequest = DISABLE;
    tgtConfig.IBIRequest = ENABLE;
    tgtConfig.IBIPayload = ENABLE;
    tgtConfig.IBIPayloadSize = HAL_I3C_PAYLOAD_1_BYTE;
    tgtConfig.MaxReadDataSize = 2048;
    tgtConfig.MaxWriteDataSize = 2048;
    tgtConfig.CtrlCapability = DISABLE;
    tgtConfig.GroupAddrCapability = DISABLE;
    tgtConfig.DataTurnAroundDuration = HAL_I3C_TURNAROUND_TIME_TSCO_LESS_12NS;
    tgtConfig.MaxReadTurnAround = 0;
    tgtConfig.MaxDataSpeed = HAL_I3C_GETMXDS_FORMAT_1;
    tgtConfig.MaxSpeedLimitation = DISABLE;
    tgtConfig.HandOffActivityState = HAL_I3C_HANDOFF_ACTIVITY_STATE_0;
    tgtConfig.HandOffDelay = DISABLE;
    tgtConfig.PendingReadMDB = DISABLE;

    HAL_I3C_Tgt_Config(&hi3c1, &tgtConfig);

    /* 6. FIFO Thresholds */
    I3C_FifoConfTypeDef fifoConfig = {0};
    fifoConfig.RxFifoThreshold = HAL_I3C_RXFIFO_THRESHOLD_1_4;
    fifoConfig.TxFifoThreshold = HAL_I3C_TXFIFO_THRESHOLD_1_4;
    fifoConfig.ControlFifo = HAL_I3C_CONTROLFIFO_DISABLE;
    HAL_I3C_SetConfigFifo(&hi3c1, &fifoConfig);

    /* 7. NVIC Interrupts:
     * NOTE: Priority must be >= configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY (5)
     * so that ISR callbacks can safely invoke FreeRTOS API functions (e.g., queues, notifications). */
    HAL_NVIC_SetPriority(I3C1_EV_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(I3C1_EV_IRQn);
    HAL_NVIC_SetPriority(I3C1_ER_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(I3C1_ER_IRQn);
    HAL_NVIC_SetPriority(GPDMA1_Channel0_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(GPDMA1_Channel0_IRQn);
}

/******************************************************************************
* Function : bsp_i3c_preload_tx_fifo
* Arthur: Venom
* Purpose: Pre-load up to 16 bytes into I3C1 TX FIFO for zero-latency private reads
* parameter: uint8_t reg -> void
* memo: None
**********************************************************************************/
static void bsp_i3c_preload_tx_fifo(uint8_t reg) {
    /* 1. Stop any running DMA */
    LL_I3C_DisableDMAReq_TX(I3C1);
    HAL_DMA_Abort(&hdma_i3c1_tx);

    /* 2. Flush TX FIFO */
    LL_I3C_RequestTxFIFOFlush(I3C1);

    /* 3. Determine available bytes and preload up to 16 bytes */
    uint8_t *shadow_win = cmis_regmap_get_shadow_window();
    uint16_t avail = (uint16_t)(CMIS_SHADOW_WINDOW_SIZE - reg);
    uint16_t preload = (avail > 16) ? 16 : avail;

    LL_I3C_ConfigTxPreload(I3C1, preload);
    for (uint16_t i = 0; i < preload; i++) {
        LL_I3C_TransmitData8(I3C1, shadow_win[reg + i]);
    }
}

/******************************************************************************
* Function : bsp_i3c_gpdma_init
* Arthur: Venom
* Purpose: Initialize I3C1 Peripheral, GPIOs, Clocks, GPDMA1 Channels, and CMIS Regmap
*          in pure MIPI I3C ENTDAA LISTEN mode (DEVR0.DAVAL = 0, awaiting Host DAA).
* parameter: void -> void
* memo: Pure ENTDAA mode (no pre-assigned DA 0x09)
**********************************************************************************/
void bsp_i3c_gpdma_init(void) {
    cmis_regmap_init();
    bsp_i3c_gpdma_hw_init();

    s_current_reg = 0x00;
    s_rx_count = 0;
    s_pending_events = 0;

    /* Pure MIPI I3C ENTDAA mode:
     * Clear DEVR0.DAVAL and DA while I3C1 is disabled so the Target always
     * enters standard LISTEN state and participates in Host ENTDAA (CCC 0x07)
     * arbitration for any valid dynamic address (0x09, 0x0A, 0x12, etc.). */
    LL_I3C_Disable(I3C1);
    LL_I3C_DisableOwnDynAddress(I3C1);
    LL_I3C_SetOwnDynamicAddress(I3C1, 0U);
    LL_I3C_Enable(I3C1);

    s_da_assigned = false;
    s_dynamic_address = 0U;

    bsp_i3c_preload_tx_fifo(0x00);

    /* Arm active target interrupts (including DAUPDIE for ENTDAA/RSTDAA/SETNEWDA) */
    WRITE_REG(hi3c1.Instance->IER, I3C_TARGET_ACTIVE_ITS);
    hi3c1.State = HAL_I3C_STATE_LISTEN;
}

/******************************************************************************
* Function : bsp_i3c_gpdma_stop
* Arthur: Venom
* Purpose: Stop I3C1 target peripheral, interrupts, and DMA before mode switch
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_stop(void) {
    LL_I3C_DisableDMAReq_TX(I3C1);
    HAL_DMA_Abort(&hdma_i3c1_tx);
    HAL_NVIC_DisableIRQ(I3C1_EV_IRQn);
    HAL_NVIC_DisableIRQ(I3C1_ER_IRQn);
    /* Disable I3C1 before clearing DEVR0.DAVAL/DA per RM0481 */
    LL_I3C_Disable(I3C1);
    LL_I3C_DisableOwnDynAddress(I3C1);
    LL_I3C_SetOwnDynamicAddress(I3C1, 0U);
    s_da_assigned = false;
    s_dynamic_address = 0;
}

/******************************************************************************
* Function : bsp_i3c_gpdma_reset
* Arthur: Venom
* Purpose: Reset I3C1 Target and DMA to clean ENTDAA LISTEN state (DAVAL = 0)
* parameter: void -> void
* memo: Pure ENTDAA mode (no pre-assigned DA 0x09)
**********************************************************************************/
void bsp_i3c_gpdma_reset(void) {
    LL_I3C_DisableDMAReq_TX(I3C1);
    HAL_DMA_Abort(&hdma_i3c1_tx);

    /* Pure MIPI I3C ENTDAA mode:
     * Disable I3C1 first so DEVR0.DAVAL/DA are guaranteed cleared before re-enabling.
     * Per MIPI I3C v1.1.1, a Target only participates in ENTDAA (CCC 0x07) when DAVAL=0. */
    LL_I3C_Disable(I3C1);
    LL_I3C_DisableOwnDynAddress(I3C1);
    LL_I3C_SetOwnDynamicAddress(I3C1, 0U);

    LL_I3C_ClearFlag_FC(I3C1);
    LL_I3C_ClearFlag_ERR(I3C1);
    LL_I3C_ClearFlag_DAUPD(I3C1);
    LL_I3C_ClearFlag_RST(I3C1);

    LL_I3C_Enable(I3C1);
    LL_I3C_RequestTxFIFOFlush(I3C1);
    LL_I3C_RequestRxFIFOFlush(I3C1);

    s_da_assigned = false;
    s_dynamic_address = 0U;
    s_current_reg = 0x00;
    s_rx_count = 0;
    bsp_i3c_preload_tx_fifo(0x00);
    WRITE_REG(I3C1->IER, I3C_TARGET_ACTIVE_ITS);

    hi3c1.State = HAL_I3C_STATE_LISTEN;
}

/******************************************************************************
* Function : bsp_i3c_gpdma_assign_da
* Arthur: Venom
* Purpose: Pre-assign Dynamic Address directly
* parameter: uint8_t da -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_assign_da(uint8_t da) {
    LL_I3C_Disable(I3C1);
    LL_I3C_SetOwnDynamicAddress(I3C1, da);
    LL_I3C_EnableOwnDynAddress(I3C1);
    LL_I3C_Enable(I3C1);

    s_dynamic_address = da;
    s_da_assigned = true;
    s_pending_events |= I3C_NOTIFY_DAU;
    hi3c1.State = HAL_I3C_STATE_READY;

    s_current_reg = 0x00;
    bsp_i3c_preload_tx_fifo(0x00);

    WRITE_REG(I3C1->IER, I3C_TARGET_ACTIVE_ITS);
}

/******************************************************************************
* Function : bsp_i3c_gpdma_request_hotjoin
* Arthur: Venom
* Purpose: Request Hot-Join broadcast (Address 0x02) to notify Controller
* parameter: void -> HAL_StatusTypeDef
* memo: None
**********************************************************************************/
HAL_StatusTypeDef bsp_i3c_gpdma_request_hotjoin(void) {
    if (s_da_assigned) return HAL_OK;
    return HAL_I3C_Tgt_HotJoinReq_IT(&hi3c1);
}

/******************************************************************************
* Function : bsp_i3c_gpdma_trigger_ibi
* Arthur: Venom
* Purpose: Send In-Band Interrupt (IBI) with 1-byte MDB payload
* parameter: uint8_t mdb -> HAL_StatusTypeDef
* memo: None
**********************************************************************************/
HAL_StatusTypeDef bsp_i3c_gpdma_trigger_ibi(uint8_t mdb) {
    static uint8_t s_ibi_payload;
    s_ibi_payload = mdb;
    return HAL_I3C_Tgt_IBIReq_IT(&hi3c1, &s_ibi_payload, 1);
}

/******************************************************************************
* Function : bsp_i3c_gpdma_is_da_assigned
* Arthur: Venom
* Purpose: Check if Target has an active Dynamic Address
* parameter: void -> bool
* memo: None
**********************************************************************************/
bool bsp_i3c_gpdma_is_da_assigned(void) {
    return s_da_assigned;
}

/******************************************************************************
* Function : bsp_i3c_gpdma_get_dynamic_address
* Arthur: Venom
* Purpose: Get currently active 7-bit Dynamic Address (or 0 if unassigned)
* parameter: void -> uint8_t
* memo: None
**********************************************************************************/
uint8_t bsp_i3c_gpdma_get_dynamic_address(void) {
    return s_dynamic_address;
}

/******************************************************************************
* Function : bsp_i3c_gpdma_get_events
* Arthur: Venom
* Purpose: Get and clear pending event flags
* parameter: void -> uint32_t
* memo: None
**********************************************************************************/
uint32_t bsp_i3c_gpdma_get_events(void) {
    uint32_t ev = s_pending_events;
    s_pending_events = 0;
    return ev;
}

/******************************************************************************
* Function : bsp_i3c_gpdma_get_and_clear_error
* Arthur: Venom
* Purpose: Get and clear last bus error
* parameter: void -> uint32_t
* memo: None
**********************************************************************************/
uint32_t bsp_i3c_gpdma_get_and_clear_error(void) {
    uint32_t err = s_last_error;
    s_last_error = 0;
    return err;
}

/******************************************************************************
* Function : bsp_i3c_gpdma_get_write_event
* Arthur: Venom
* Purpose: Check if a Master Write transfer occurred and retrieve payload
* parameter: uint8_t *reg, uint16_t *len, uint8_t *data, uint16_t max_len -> bool
* memo: None
**********************************************************************************/
bool bsp_i3c_gpdma_get_write_event(uint8_t *reg, uint16_t *len, uint8_t *data, uint16_t max_len) {
    if (!s_write_event_flag) return false;
    *reg = s_last_write_reg;
    *len = s_last_write_len;
    if (data && max_len > 0) {
        uint16_t copy_len = (*len > max_len) ? max_len : *len;
        memcpy(data, (const void *)s_last_write_data, copy_len);
    }
    s_write_event_flag = false;
    return true;
}

/******************************************************************************
* Function : bsp_i3c_gpdma_get_read_event
* Arthur: Venom
* Purpose: Check if a Master Read transfer occurred and retrieve read info
* parameter: uint8_t *reg, uint16_t *len -> bool
* memo: None
**********************************************************************************/
bool bsp_i3c_gpdma_get_read_event(uint8_t *reg, uint16_t *len) {
    if (!s_read_event_flag) return false;
    *reg = s_last_read_reg;
    *len = s_last_read_len;
    s_read_event_flag = false;
    return true;
}

/* ========================================================================= */
/* Option A: Hybrid Trigger State Machine                                    */
/* ========================================================================= */

/******************************************************************************
* Function : bsp_i3c_gpdma_ev_irq_handler
* Arthur: Venom
* Purpose: I3C1 Event IRQ Handler (called from stm32h5xx_it.c)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_ev_irq_handler(void) {
    uint32_t evr = READ_REG(I3C1->EVR);
    uint32_t ier = READ_REG(I3C1->IER);
    uint32_t active = evr & ier;

    /* 1. RX FIFO Not Empty: Master is writing bytes */
    if (active & I3C_EVR_RXFNEF) {
        while (READ_BIT(I3C1->EVR, I3C_EVR_RXFNEF)) {
            uint8_t b = (uint8_t)LL_I3C_ReceiveData8(I3C1);
            if (s_rx_count == 0) {
                /* First byte: sub-address register offset */
                s_current_reg = b;
                /* Zero-latency preload up to 16 bytes for upcoming read */
                bsp_i3c_preload_tx_fifo(s_current_reg);
            } else {
                /* Subsequent bytes: Master write data payload */
                if ((uint16_t)(s_rx_count - 1) < sizeof(s_rx_raw_buf)) {
                    s_rx_raw_buf[s_rx_count - 1] = b;
                }
            }
            s_rx_count++;
        }
    }

    /* 2. Frame Complete: Master completed Write or Read transaction */
    if (active & I3C_EVR_FCF) {
        LL_I3C_ClearFlag_FC(I3C1);
        LL_I3C_ClearFlag_ERR(I3C1);

        uint32_t dir = LL_I3C_GetMessageDirection(I3C1);
        uint32_t xcnt = LL_I3C_GetXferDataCount(I3C1);

        if (dir == LL_I3C_MESSAGE_DIRECTION_WRITE) {
            if (s_rx_count > 1) {
                /* Host Write transaction completed */
                LL_I3C_DisableDMAReq_TX(I3C1);
                HAL_DMA_Abort(&hdma_i3c1_tx);
                LL_I3C_RequestTxFIFOFlush(I3C1);

                uint8_t *shadow_win = cmis_regmap_get_shadow_window();
                uint16_t w_len = s_rx_count - 1;
                for (uint16_t i = 0; i < w_len; i++) {
                    uint8_t a = (s_current_reg + i) & 0xFF;
                    shadow_win[a] = s_rx_raw_buf[i];
                    if (i < sizeof(s_last_write_data)) {
                        s_last_write_data[i] = s_rx_raw_buf[i];
                    }
                }
                cmis_regmap_commit_write(s_current_reg, w_len);

                s_last_write_reg = s_current_reg;
                s_last_write_len = w_len;
                s_write_event_flag = true;

                /* Notify Host Management Task that Master wrote new configuration */
                AppEvents_Notify(APP_TASK_HOST, HOST_EVT_BUS_WRITE);

                s_current_reg = (s_current_reg + w_len) & 0xFF;
                bsp_i3c_preload_tx_fifo(s_current_reg);
                s_rx_count = 0;
            } else if (s_rx_count == 1) {
                /* Repeated Start Read setup: ONLY register offset was written.
                 * DO NOT flush TX FIFO! Preloaded 16 bytes must remain intact!
                 * If available data > 16 bytes, arm GPDMA TX for remaining bytes. */
                uint8_t *shadow_win = cmis_regmap_get_shadow_window();
                uint16_t avail = (uint16_t)(CMIS_SHADOW_WINDOW_SIZE - s_current_reg);
                if (avail > 16) {
                    HAL_DMA_Start(&hdma_i3c1_tx,
                                  (uint32_t)&shadow_win[s_current_reg + 16],
                                  (uint32_t)&I3C1->TDR,
                                  avail - 16);
                    LL_I3C_EnableDMAReq_TX(I3C1);
                }
                s_rx_count = 0;
            } else {
                s_rx_count = 0;
            }
        } else {
            /* Master completed Read transaction */
            LL_I3C_DisableDMAReq_TX(I3C1);
            HAL_DMA_Abort(&hdma_i3c1_tx);
            LL_I3C_RequestTxFIFOFlush(I3C1);

            s_last_read_reg = s_current_reg;
            s_last_read_len = (uint16_t)xcnt;
            s_read_event_flag = true;

            s_current_reg = (s_current_reg + s_last_read_len) & 0xFF;
            bsp_i3c_preload_tx_fifo(s_current_reg);
            s_rx_count = 0;
        }

        WRITE_REG(I3C1->IER, I3C_TARGET_ACTIVE_ITS);
    }

    /* 3. Dynamic Address Update (ENTDAA / RSTDAA / SETNEWDA) */
    if (active & I3C_EVR_DAUPDF) {
        LL_I3C_ClearFlag_DAUPD(I3C1);
        if (LL_I3C_IsEnabledOwnDynAddress(I3C1)) {
            s_dynamic_address = (uint8_t)LL_I3C_GetOwnDynamicAddress(I3C1);
            s_da_assigned = true;
            s_entdaa_count++;
            s_pending_events |= I3C_NOTIFY_DAU;
            hi3c1.State = HAL_I3C_STATE_READY;
            WRITE_REG(I3C1->IER, I3C_TARGET_ACTIVE_ITS);
            s_current_reg = 0x00;
            bsp_i3c_preload_tx_fifo(0x00);
        } else {
            /* Dynamic Address Cleared via Broadcast RSTDAA (CCC 0x06)
             * Request dynamic handover to Legacy I2C mode on PB6/PB7 (Address 0x50) */
            s_dynamic_address = 0;
            s_da_assigned = false;
            s_rstdaa_count++;
            s_pending_events |= I3C_NOTIFY_DAU;
            bsp_mode_switch_request_i2c();
        }
    }

    /* 4. Target Reset (RSTACT CCC) */
    if (active & I3C_EVR_RSTF) {
        LL_I3C_ClearFlag_RST(I3C1);
        s_pending_events |= I3C_NOTIFY_RSTACT;
        s_da_assigned = false;
        s_dynamic_address = 0;
        s_current_reg = 0x00;
        s_rx_count = 0;
        bsp_i3c_preload_tx_fifo(0x00);
        WRITE_REG(I3C1->IER, I3C_TARGET_ACTIVE_ITS);
        hi3c1.State = HAL_I3C_STATE_LISTEN;
    }

    /* 5. Direct CCCs */
    if (active & I3C_EVR_STAF) {
        LL_I3C_ClearFlag_STA(I3C1);
        s_pending_events |= I3C_NOTIFY_GETSTATUS;
    }
    if (active & I3C_EVR_GETF) {
        LL_I3C_ClearFlag_GET(I3C1);
        s_pending_events |= I3C_NOTIFY_GETx;
    }
    if (active & I3C_EVR_IBIENDF) {
        LL_I3C_ClearFlag_IBIEND(I3C1);
        s_pending_events |= I3C_NOTIFY_IBIEND;
    }
}

/******************************************************************************
* Function : bsp_i3c_gpdma_er_irq_handler
* Arthur: Venom
* Purpose: I3C1 Error IRQ Handler (called from stm32h5xx_it.c)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_er_irq_handler(void) {
    uint32_t ser = READ_REG(I3C1->SER);
    LL_I3C_ClearFlag_ERR(I3C1);

    if ((ser & ~I3C_SER_STALL) != 0) {
        s_last_error = ser;

        LL_I3C_DisableDMAReq_TX(I3C1);
        HAL_DMA_Abort(&hdma_i3c1_tx);

        LL_I3C_RequestRxFIFOFlush(I3C1);
        LL_I3C_RequestTxFIFOFlush(I3C1);

        s_rx_count = 0;
        bsp_i3c_preload_tx_fifo(s_current_reg);
        WRITE_REG(I3C1->IER, I3C_TARGET_ACTIVE_ITS);
        hi3c1.State = HAL_I3C_STATE_READY;
    }
}

/******************************************************************************
* Function : bsp_i3c_gpdma_tx_dma_irq_handler
* Arthur: Venom
* Purpose: GPDMA1 Channel 0 IRQ Handler (called from stm32h5xx_it.c)
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_tx_dma_irq_handler(void) {
    HAL_DMA_IRQHandler(&hdma_i3c1_tx);
}

/******************************************************************************
* Function : bsp_i3c_gpdma_dump_hw_regs
* Arthur: Venom
* Purpose: Diagnostic print of I3C & GPDMA hardware registers
* parameter: void -> void
* memo: None
**********************************************************************************/
void bsp_i3c_gpdma_dump_hw_regs(void) {
    printf("\r\n[I3C1 HW Register Dump]\r\n");
    printf("  CR       : 0x%08lX\r\n", (unsigned long)READ_REG(I3C1->CR));
    printf("  CFGR     : 0x%08lX\r\n", (unsigned long)READ_REG(I3C1->CFGR));
    printf("  DEVR0    : 0x%08lX\r\n", (unsigned long)READ_REG(I3C1->DEVR0));
    printf("  SR       : 0x%08lX\r\n", (unsigned long)READ_REG(I3C1->SR));
    printf("  EVR      : 0x%08lX\r\n", (unsigned long)READ_REG(I3C1->EVR));
    printf("  IER      : 0x%08lX\r\n", (unsigned long)READ_REG(I3C1->IER));
    printf("  SER      : 0x%08lX\r\n", (unsigned long)READ_REG(I3C1->SER));

    printf("\r\n[GPDMA1 Channel 0 Register Dump]\r\n");
    printf("  CCR      : 0x%08lX\r\n", (unsigned long)READ_REG(GPDMA1_Channel0->CCR));
    printf("  CSR      : 0x%08lX\r\n", (unsigned long)READ_REG(GPDMA1_Channel0->CSR));
    printf("  CTR1     : 0x%08lX\r\n", (unsigned long)READ_REG(GPDMA1_Channel0->CTR1));
    printf("  CTR2     : 0x%08lX\r\n", (unsigned long)READ_REG(GPDMA1_Channel0->CTR2));
    printf("  CBR1     : 0x%08lX (Block size: %lu)\r\n",
           (unsigned long)READ_REG(GPDMA1_Channel0->CBR1),
           (unsigned long)(READ_REG(GPDMA1_Channel0->CBR1) & 0xFFFF));
    printf("  CSAR     : 0x%08lX\r\n", (unsigned long)READ_REG(GPDMA1_Channel0->CSAR));
    printf("  CDAR     : 0x%08lX\r\n\r\n", (unsigned long)READ_REG(GPDMA1_Channel0->CDAR));
}
