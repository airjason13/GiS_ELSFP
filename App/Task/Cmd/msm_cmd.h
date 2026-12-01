#ifndef MSM_CMD_H
#define MSM_CMD_H

/* Cmd Task context only. */
void MsmCmd_Status(void);
void Cmd_SetMsmState(unsigned argc, char *const argv[]);
void Cmd_SetMsmReset(unsigned argc, char *const argv[]);
void Cmd_SetMsmLowPower(unsigned argc, char *const argv[]);
void Cmd_SetMsmFault(unsigned argc, char *const argv[]);
void Cmd_SetMsmDone(unsigned argc, char *const argv[]);


#endif
