/**
  ******************************************************************************
  * @file    mock_sim.h
  * @brief   Mock Physical Simulation Engine & Fault Injection Interface
  *          Provides dynamic thermal-optical coupling and intentional fault testing.
  ******************************************************************************
  */
#ifndef APP_MOCK_SIM_H
#define APP_MOCK_SIM_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Mock Fault Injection Bitmasks */
#define MOCK_FAULT_NONE              0x00000000U
#define MOCK_FAULT_MODULE            (1U << 0)  /* General module safety fault */
#define MOCK_FAULT_LASER             (1U << 1)  /* Laser hardware/LDD failure */
#define MOCK_FAULT_TEC               (1U << 2)  /* TEC thermal controller failure */

/******************************************************************************
* Function : MockSim_Init
* Arthur: Venom
* Purpose: Initialize mock physical simulation parameters and fault states
* parameter: void -> void
* memo: None
**********************************************************************************/
void MockSim_Init(void);

/******************************************************************************
* Function : MockSim_SetForcedTemp
* Arthur: Venom
* Purpose: Inject forced TEC temperature for over-temperature alarm testing
* parameter: int32_t temp_mdegC -> void
* memo: None
**********************************************************************************/
void MockSim_SetForcedTemp(int32_t temp_mdegC);

/******************************************************************************
* Function : MockSim_GetForcedTemp
* Arthur: Venom
* Purpose: Retrieve currently injected forced temperature in millidegrees Celsius
* parameter: void -> int32_t
* memo: None
**********************************************************************************/
int32_t MockSim_GetForcedTemp(void);

/******************************************************************************
* Function : MockSim_SetFaultMask
* Arthur: Venom
* Purpose: Inject or clear safety fault bitmasks in mock environment
* parameter: uint32_t fault_mask -> void
* memo: None
**********************************************************************************/
void MockSim_SetFaultMask(uint32_t fault_mask);

/******************************************************************************
* Function : MockSim_GetFaultMask
* Arthur: Venom
* Purpose: Retrieve currently injected fault bitmasks
* parameter: void -> uint32_t
* memo: None
**********************************************************************************/
uint32_t MockSim_GetFaultMask(void);

/******************************************************************************
* Function : MockSim_SetActiveLaserCount
* Arthur: Venom
* Purpose: Update count of active emitting laser channels for thermal coupling
* parameter: uint8_t count -> void
* memo: None
**********************************************************************************/
void MockSim_SetActiveLaserCount(uint8_t count);

/******************************************************************************
* Function : MockSim_GetActiveLaserCount
* Arthur: Venom
* Purpose: Get count of active emitting laser channels
* parameter: void -> uint8_t
* memo: None
**********************************************************************************/
uint8_t MockSim_GetActiveLaserCount(void);

/******************************************************************************
* Function : MockSim_Reset
* Arthur: Venom
* Purpose: Clear all forced injections and reset simulation state to nominal
* parameter: void -> void
* memo: None
**********************************************************************************/
void MockSim_Reset(void);

/******************************************************************************
* Function : MockSim_PrintStatus
* Arthur: Venom
* Purpose: Print mock simulation status to diagnostic console
* parameter: void -> void
* memo: None
**********************************************************************************/
void MockSim_PrintStatus(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_MOCK_SIM_H */
