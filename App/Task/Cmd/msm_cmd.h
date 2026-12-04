#ifndef MSM_CMD_H
#define MSM_CMD_H

/* Cmd Task handlers; argc/argv contain only value arguments. */
void Cmd_GetMsmStatus(unsigned argc, char *const argv[]);
void Cmd_GetMsmReset(unsigned argc, char *const argv[]);
void Cmd_GetMsmLowPower(unsigned argc, char *const argv[]);
void Cmd_GetMsmFault(unsigned argc, char *const argv[]);
void Cmd_SetMsmState(unsigned argc, char *const argv[]);
void Cmd_SetMsmReset(unsigned argc, char *const argv[]);
void Cmd_SetMsmLowPower(unsigned argc, char *const argv[]);
void Cmd_SetMsmFault(unsigned argc, char *const argv[]);

#endif
