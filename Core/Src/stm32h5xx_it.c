/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    stm32h5xx_it.c
  * @brief   Interrupt Service Routines.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "stm32h5xx_it.h"
/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "platform_uart_irq.h"
#include "platform_i2c.h"
#include "bsp_i3c_gpdma.h"
#include "bsp_i2c_slave.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN TD */

/* USER CODE END TD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/* External variables --------------------------------------------------------*/
extern TIM_HandleTypeDef htim7;

/* USER CODE BEGIN EV */

/* USER CODE END EV */

/******************************************************************************/
/*           Cortex Processor Interruption and Exception Handlers          */
/******************************************************************************/
/**
  * @brief This function handles Non maskable interrupt.
  */
void NMI_Handler(void)
{
  /* USER CODE BEGIN NonMaskableInt_IRQn 0 */

  /* USER CODE END NonMaskableInt_IRQn 0 */
  /* USER CODE BEGIN NonMaskableInt_IRQn 1 */
   while (1)
  {
  }
  /* USER CODE END NonMaskableInt_IRQn 1 */
}

/**
  * @brief This function handles Hard fault interrupt.
  */
void HardFault_Handler(void)
{
  /* USER CODE BEGIN HardFault_IRQn 0 */

  /* USER CODE END HardFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_HardFault_IRQn 0 */
    /* USER CODE END W1_HardFault_IRQn 0 */
  }
}

/**
  * @brief This function handles Memory management fault.
  */
void MemManage_Handler(void)
{
  /* USER CODE BEGIN MemoryManagement_IRQn 0 */

  /* USER CODE END MemoryManagement_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_MemoryManagement_IRQn 0 */
    /* USER CODE END W1_MemoryManagement_IRQn 0 */
  }
}

/**
  * @brief This function handles Pre-fetch fault, memory access fault.
  */
void BusFault_Handler(void)
{
  /* USER CODE BEGIN BusFault_IRQn 0 */

  /* USER CODE END BusFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_BusFault_IRQn 0 */
    /* USER CODE END W1_BusFault_IRQn 0 */
  }
}

/**
  * @brief This function handles Undefined instruction or illegal state.
  */
void UsageFault_Handler(void)
{
  /* USER CODE BEGIN UsageFault_IRQn 0 */

  /* USER CODE END UsageFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_UsageFault_IRQn 0 */
    /* USER CODE END W1_UsageFault_IRQn 0 */
  }
}

/**
  * @brief This function handles Debug monitor.
  */
void DebugMon_Handler(void)
{
  /* USER CODE BEGIN DebugMonitor_IRQn 0 */

  /* USER CODE END DebugMonitor_IRQn 0 */
  /* USER CODE BEGIN DebugMonitor_IRQn 1 */

  /* USER CODE END DebugMonitor_IRQn 1 */
}

/******************************************************************************/
/* STM32H5xx Peripheral Interrupt Handlers                                    */
/* Add here the Interrupt Handlers for the used peripherals.                  */
/* For the available peripheral interrupt handler names,                      */
/* please refer to the startup file (startup_stm32h5xx.s).                    */
/******************************************************************************/

/**
  * @brief This function handles EXTI Line13 interrupt.
  */
void EXTI13_IRQHandler(void)
{
  /* USER CODE BEGIN EXTI13_IRQn 0 */

  /* USER CODE END EXTI13_IRQn 0 */
  BSP_PB_IRQHandler(BUTTON_USER);
  /* USER CODE BEGIN EXTI13_IRQn 1 */

  /* USER CODE END EXTI13_IRQn 1 */
}

/**
  * @brief This function handles TIM7 global interrupt.
  */
void TIM7_IRQHandler(void)
{
  /* USER CODE BEGIN TIM7_IRQn 0 */

  /* USER CODE END TIM7_IRQn 0 */
  HAL_TIM_IRQHandler(&htim7);
  /* USER CODE BEGIN TIM7_IRQn 1 */

  /* USER CODE END TIM7_IRQn 1 */
}

/* USER CODE BEGIN 1 */
void USART2_IRQHandler(void)
{
  PlatformUartIrq_Handler();
}

/******************************************************************************
* Function : I3C1_EV_IRQHandler
* Arthur: Venom
* Purpose: Handle I3C1 Event interrupt and dispatch to bsp_i3c_gpdma_ev_irq_handler
* parameter: void -> void
* memo: None
**********************************************************************************/
void I3C1_EV_IRQHandler(void)
{
  bsp_i3c_gpdma_ev_irq_handler();
}

/******************************************************************************
* Function : I3C1_ER_IRQHandler
* Arthur: Venom
* Purpose: Handle I3C1 Error interrupt and dispatch to bsp_i3c_gpdma_er_irq_handler
* parameter: void -> void
* memo: None
**********************************************************************************/
void I3C1_ER_IRQHandler(void)
{
  bsp_i3c_gpdma_er_irq_handler();
}

/******************************************************************************
* Function : I2C1_EV_IRQHandler
* Arthur: Venom
* Purpose: Handle I2C1 Event interrupt and dispatch to bsp_i2c_slave_ev_irq_handler
* parameter: void -> void
* memo: None
**********************************************************************************/
void I2C1_EV_IRQHandler(void)
{
  bsp_i2c_slave_ev_irq_handler();
}

/******************************************************************************
* Function : I2C1_ER_IRQHandler
* Arthur: Venom
* Purpose: Handle I2C1 Error interrupt and dispatch to bsp_i2c_slave_er_irq_handler
* parameter: void -> void
* memo: None
**********************************************************************************/
void I2C1_ER_IRQHandler(void)
{
  bsp_i2c_slave_er_irq_handler();
}

/******************************************************************************
* Function : GPDMA1_Channel0_IRQHandler
* Arthur: Venom
* Purpose: Handle GPDMA1 Channel 0 interrupt and dispatch to bsp_i3c_gpdma_tx_dma_irq_handler
* parameter: void -> void
* memo: None
**********************************************************************************/
void GPDMA1_Channel0_IRQHandler(void)
{
  bsp_i3c_gpdma_tx_dma_irq_handler();
}

/******************************************************************************
* Function : I2C2_EV_IRQHandler
* Arthur: Venom
* Purpose: Handle I2C2 Master Event interrupt and dispatch to platform_i2c2_ev_irq_handler
* parameter: void -> void
* memo: Option A I2C2 Master (PB10/PB12) for Laser Driver and TEC devices
**********************************************************************************/
void I2C2_EV_IRQHandler(void)
{
  platform_i2c2_ev_irq_handler();
}

/******************************************************************************
* Function : I2C2_ER_IRQHandler
* Arthur: Venom
* Purpose: Handle I2C2 Master Error interrupt and dispatch to platform_i2c2_er_irq_handler
* parameter: void -> void
* memo: Option A I2C2 Master (PB10/PB12) error handling
**********************************************************************************/
void I2C2_ER_IRQHandler(void)
{
  platform_i2c2_er_irq_handler();
}

/******************************************************************************
* Function : GPDMA1_Channel1_IRQHandler
* Arthur: Venom
* Purpose: Handle GPDMA1 Channel 1 interrupt for I2C2 Master TX DMA
* parameter: void -> void
* memo: Request GPDMA1_REQUEST_I2C2_TX (16)
**********************************************************************************/
void GPDMA1_Channel1_IRQHandler(void)
{
  platform_i2c2_tx_dma_irq_handler();
}

/******************************************************************************
* Function : GPDMA1_Channel2_IRQHandler
* Arthur: Venom
* Purpose: Handle GPDMA1 Channel 2 interrupt for I2C2 Master RX DMA
* parameter: void -> void
* memo: Request GPDMA1_REQUEST_I2C2_RX (15)
**********************************************************************************/
void GPDMA1_Channel2_IRQHandler(void)
{
  platform_i2c2_rx_dma_irq_handler();
}

/* USER CODE END 1 */
