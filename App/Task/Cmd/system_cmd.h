#ifndef SYSTEM_CMD_H
#define SYSTEM_CMD_H

/* Print task status and stack watermarks; Cmd Task context only. */
void SystemCmd_Status(void);
/******************************************************************************
* Function : Cmd_GetSystemVersion
* Arthur: Venom
* Purpose: CLI handler prototype to display firmware version, build ID, build time, and active bank
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
void Cmd_GetSystemVersion(unsigned argc, char *const argv[]);

#endif
