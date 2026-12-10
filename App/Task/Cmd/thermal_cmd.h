#ifndef THERMAL_CMD_H
#define THERMAL_CMD_H

void Cmd_GetTecTemperature(unsigned argc, char *const argv[]);
void Cmd_GetTecCurrent(unsigned argc, char *const argv[]);
void Cmd_GetModuleTemperature(unsigned argc, char *const argv[]);
void Cmd_GetDdmStatus(unsigned argc, char *const argv[]);
void Cmd_SetTecTemperature(unsigned argc, char *const argv[]);
void Cmd_SetTecCurrent(unsigned argc, char *const argv[]);
void Cmd_SetModuleTemperature(unsigned argc, char *const argv[]);

#endif /* THERMAL_CMD_H */
