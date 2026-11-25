/**
  ******************************************************************************
  * @file    mock_cmd.h
  * @brief   Mock Simulation CLI Commands Header
  ******************************************************************************
  */
#ifndef APP_MOCK_CMD_H
#define APP_MOCK_CMD_H

#ifdef __cplusplus
extern "C" {
#endif

/******************************************************************************
* Function : Cmd_GetMockStatus
* Arthur: Venom
* Purpose: CLI handler to display mock physical simulation status and injection states
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
void Cmd_GetMockStatus(unsigned argc, char *const argv[]);

/******************************************************************************
* Function : Cmd_SetMockTemp
* Arthur: Venom
* Purpose: CLI handler to inject forced TEC temperature for over-temperature alarm testing
* parameter: unsigned argc, char *const argv[] -> void
* memo: Value in millidegrees Celsius (e.g. 55000 = 55.0 C, 0 = clear)
**********************************************************************************/
void Cmd_SetMockTemp(unsigned argc, char *const argv[]);

/******************************************************************************
* Function : Cmd_SetMockFault
* Arthur: Venom
* Purpose: CLI handler to inject or clear intentional safety faults
* parameter: unsigned argc, char *const argv[] -> void
* memo: Value: 1 (module), laser, tec, or 0 (clear)
**********************************************************************************/
void Cmd_SetMockFault(unsigned argc, char *const argv[]);

/******************************************************************************
* Function : Cmd_SetMockReset
* Arthur: Venom
* Purpose: CLI handler to reset mock simulation to nominal defaults
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
void Cmd_SetMockReset(unsigned argc, char *const argv[]);

#ifdef __cplusplus
}
#endif

#endif /* APP_MOCK_CMD_H */
