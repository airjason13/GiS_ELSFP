#ifndef THERMAL_CMD_H
#define THERMAL_CMD_H

void Cmd_GetThermalStatus(unsigned argc, char *const argv[]);
void Cmd_GetDdmStatus(unsigned argc, char *const argv[]);
void Cmd_SetTecTemperature(unsigned argc, char *const argv[]);
void Cmd_SetTecCurrent(unsigned argc, char *const argv[]);
void Cmd_SetModuleTemperature(unsigned argc, char *const argv[]);

#endif /* THERMAL_CMD_H */
