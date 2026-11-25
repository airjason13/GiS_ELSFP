/**
  ******************************************************************************
  * @file    mock_sim.c
  * @brief   Mock Physical Simulation Management & Injection Implementation
  ******************************************************************************
  */
#include "mock_sim.h"
#include "shared_data.h"
#include "platform_log.h"
#include "app_freertos.h"
#include <stdio.h>

static int32_t s_forced_temp_mdegC = 0;
static uint32_t s_mock_fault_mask = MOCK_FAULT_NONE;
static uint8_t s_active_laser_count = 0U;

/******************************************************************************
* Function : MockSim_Init
* Arthur: Venom
* Purpose: Initialize mock physical simulation parameters and fault states
* parameter: void -> void
* memo: None
**********************************************************************************/
void MockSim_Init(void)
{
    s_forced_temp_mdegC = 0;
    s_mock_fault_mask = MOCK_FAULT_NONE;
    s_active_laser_count = 0U;
}

/******************************************************************************
* Function : MockSim_SetForcedTemp
* Arthur: Venom
* Purpose: Inject forced TEC temperature for over-temperature alarm testing
* parameter: int32_t temp_mdegC -> void
* memo: Set 0 to disable forced override and restore thermodynamic simulation
**********************************************************************************/
void MockSim_SetForcedTemp(int32_t temp_mdegC)
{
    s_forced_temp_mdegC = temp_mdegC;
}

/******************************************************************************
* Function : MockSim_GetForcedTemp
* Arthur: Venom
* Purpose: Retrieve currently injected forced temperature in millidegrees Celsius
* parameter: void -> int32_t
* memo: Returns 0 if automatic thermodynamic simulation is active
**********************************************************************************/
int32_t MockSim_GetForcedTemp(void)
{
    return s_forced_temp_mdegC;
}

/******************************************************************************
* Function : MockSim_SetFaultMask
* Arthur: Venom
* Purpose: Inject or clear safety fault bitmasks in mock environment
* parameter: uint32_t fault_mask -> void
* memo: Automatically synchronizes SharedData fault latch
**********************************************************************************/
void MockSim_SetFaultMask(uint32_t fault_mask)
{
    s_mock_fault_mask = fault_mask;
    uint32_t now = osKernelGetTickCount();
    if (fault_mask != MOCK_FAULT_NONE) {
        /* Latch safety fault in SharedData */
        SharedData_LatchFault(fault_mask, now);
    } else {
        /* Clear all faults */
        SharedData_ClearFault(0xFFFFFFFFU, now);
    }
}

/******************************************************************************
* Function : MockSim_GetFaultMask
* Arthur: Venom
* Purpose: Retrieve currently injected fault bitmasks
* parameter: void -> uint32_t
* memo: None
**********************************************************************************/
uint32_t MockSim_GetFaultMask(void)
{
    return s_mock_fault_mask;
}

/******************************************************************************
* Function : MockSim_SetActiveLaserCount
* Arthur: Venom
* Purpose: Update count of active emitting laser channels for thermal coupling
* parameter: uint8_t count -> void
* memo: Thread-safe atomic single byte write
**********************************************************************************/
void MockSim_SetActiveLaserCount(uint8_t count)
{
    s_active_laser_count = count;
}

/******************************************************************************
* Function : MockSim_GetActiveLaserCount
* Arthur: Venom
* Purpose: Get count of active emitting laser channels
* parameter: void -> uint8_t
* memo: Thread-safe atomic single byte read
**********************************************************************************/
uint8_t MockSim_GetActiveLaserCount(void)
{
    return s_active_laser_count;
}

/******************************************************************************
* Function : MockSim_Reset
* Arthur: Venom
* Purpose: Clear all forced injections and reset simulation state to nominal
* parameter: void -> void
* memo: Restores 25C setpoint and clears all fault flags
**********************************************************************************/
void MockSim_Reset(void)
{
    s_forced_temp_mdegC = 0;
    s_mock_fault_mask = MOCK_FAULT_NONE;
    SharedData_ClearFault(0xFFFFFFFFU, osKernelGetTickCount());
}

/******************************************************************************
* Function : MockSim_PrintStatus
* Arthur: Venom
* Purpose: Print mock simulation status to diagnostic console
* parameter: void -> void
* memo: None
**********************************************************************************/
void MockSim_PrintStatus(void)
{
    debug_printf("\r\n================ Mock Physical Simulation Status ================\r\n");
    debug_printf("  Simulation Mode   : ENABLED (Link-Time Non-Intrusive Mock)\r\n");
    debug_printf("  Active Lasers     : %u / 8 channels emitting\r\n", (unsigned)s_active_laser_count);
    if (s_forced_temp_mdegC > 0) {
        debug_printf("  Forced Temp Inj   : ACTIVE (Forced: %ld.%03ld C)\r\n",
                     (long)(s_forced_temp_mdegC / 1000), (long)(s_forced_temp_mdegC % 1000));
    } else {
        debug_printf("  Forced Temp Inj   : INACTIVE (Automatic Thermodynamic Model Active)\r\n");
    }
    debug_printf("  Injected Faults   : 0x%08lX (Module:%u Laser:%u TEC:%u)\r\n",
                 (unsigned long)s_mock_fault_mask,
                 (unsigned)((s_mock_fault_mask & MOCK_FAULT_MODULE) != 0U),
                 (unsigned)((s_mock_fault_mask & MOCK_FAULT_LASER) != 0U),
                 (unsigned)((s_mock_fault_mask & MOCK_FAULT_TEC) != 0U));
    debug_printf("=================================================================\r\n");
}
