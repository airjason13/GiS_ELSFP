/**
  ******************************************************************************
  * @file    mock_cmd.c
  * @brief   Mock Simulation CLI Commands Implementation
  ******************************************************************************
  */
#include "mock_cmd.h"
#include "mock_sim.h"
#include "platform_log.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/******************************************************************************
* Function : Cmd_GetMockStatus
* Arthur: Venom
* Purpose: CLI handler to display mock physical simulation status and injection states
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
void Cmd_GetMockStatus(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    MockSim_PrintStatus();
}

/******************************************************************************
* Function : Cmd_SetMockTemp
* Arthur: Venom
* Purpose: CLI handler to inject forced TEC temperature for over-temperature alarm testing
* parameter: unsigned argc, char *const argv[] -> void
* memo: Value in millidegrees Celsius (e.g. 55000 = 55.0 C, 0 = clear)
**********************************************************************************/
void Cmd_SetMockTemp(unsigned argc, char *const argv[])
{
    if (argc < 1U || argv[0] == NULL) {
        debug_printf("[CMD] Usage: set mock temp <mdegC> (e.g. 55000 for 55.0 C, 0 to clear)\r\n");
        return;
    }

    int32_t val = (int32_t)strtol(argv[0], NULL, 10);
    if (val < 0 || val > 120000) {
        debug_printf("[CMD] Invalid temp: range 0..120000 mdegC (0.0 .. 120.0 C)\r\n");
        return;
    }

    MockSim_SetForcedTemp(val);
    if (val > 0) {
        debug_printf("[CMD] Injected forced TEC temperature: %ld.%03ld C (%ld mdegC)\r\n",
                     (long)(val / 1000), (long)(val % 1000), (long)val);
        if (val >= 50000) {
            debug_printf("[CMD] >> NOTICE: Value >= 50.0 C will trigger CMIS_INT_FLAG_TEMP_ALARM (0x04)!\r\n");
        }
    } else {
        debug_printf("[CMD] Forced temperature injection CLEARED; restoring thermodynamic model (~25.0 C)\r\n");
    }
}

/******************************************************************************
* Function : Cmd_SetMockFault
* Arthur: Venom
* Purpose: CLI handler to inject or clear intentional safety faults
* parameter: unsigned argc, char *const argv[] -> void
* memo: Value: 1 (module), laser, tec, or 0 (clear)
**********************************************************************************/
void Cmd_SetMockFault(unsigned argc, char *const argv[])
{
    if (argc < 1U || argv[0] == NULL) {
        debug_printf("[CMD] Usage: set mock fault <1|0|module|laser|tec>\r\n");
        return;
    }

    const char *arg = argv[0];
    if (strcmp(arg, "1") == 0 || strcmp(arg, "module") == 0) {
        MockSim_SetFaultMask(MOCK_FAULT_MODULE);
        debug_printf("[CMD] Injected MODULE SAFETY FAULT (0x01) -> CMIS Module State=FAULT (0x05), Reg 0x08 Bit 1 set\r\n");
    } else if (strcmp(arg, "laser") == 0) {
        MockSim_SetFaultMask(MOCK_FAULT_LASER);
        debug_printf("[CMD] Injected LASER FAULT (0x02) -> Laser output forced to 0 uW\r\n");
    } else if (strcmp(arg, "tec") == 0) {
        MockSim_SetFaultMask(MOCK_FAULT_TEC);
        debug_printf("[CMD] Injected TEC FAULT (0x04)\r\n");
    } else if (strcmp(arg, "0") == 0 || strcmp(arg, "none") == 0 || strcmp(arg, "clear") == 0) {
        MockSim_SetFaultMask(MOCK_FAULT_NONE);
        debug_printf("[CMD] Safety faults CLEARED; system restored to normal\r\n");
    } else {
        debug_printf("[CMD] Unknown fault type '%s'. Use 1, module, laser, tec, or 0\r\n", arg);
    }
}

/******************************************************************************
* Function : Cmd_SetMockReset
* Arthur: Venom
* Purpose: CLI handler to reset mock simulation to nominal defaults
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
void Cmd_SetMockReset(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    MockSim_Reset();
    debug_printf("[CMD] Mock physical simulation reset to nominal defaults (25.0 C, 0 faults)\r\n");
}
