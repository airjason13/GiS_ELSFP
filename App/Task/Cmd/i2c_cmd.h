#ifndef I2C_CMD_H
#define I2C_CMD_H

#ifdef __cplusplus
extern "C" {
#endif

/******************************************************************************
* Function : Cmd_GetI2cStatus
* Arthur: Venom
* Purpose: CLI handler to display I2C2 Master speed, PB10/PB12 line state, and transfer counters
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: get i2c status
**********************************************************************************/
void Cmd_GetI2cStatus(unsigned argc, char *const argv[]);

/******************************************************************************
* Function : Cmd_GetI2cScan
* Arthur: Venom
* Purpose: CLI handler to scan 7-bit I2C addresses (0x08..0x77) on I2C2 Master bus
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: get i2c scan
**********************************************************************************/
void Cmd_GetI2cScan(unsigned argc, char *const argv[]);

/******************************************************************************
* Function : Cmd_GetI2cRead
* Arthur: Venom
* Purpose: CLI handler to read 1..32 bytes from an I2C2 slave register (8-bit or 16-bit reg addr)
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: get i2c read <addr7> <reg> <len>
**********************************************************************************/
void Cmd_GetI2cRead(unsigned argc, char *const argv[]);

/******************************************************************************
* Function : Cmd_SetI2cWrite
* Arthur: Venom
* Purpose: CLI handler to write 1 byte to an I2C2 slave register (8-bit or 16-bit reg addr)
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: set i2c write <addr7> <reg> <val>
**********************************************************************************/
void Cmd_SetI2cWrite(unsigned argc, char *const argv[]);

/******************************************************************************
* Function : Cmd_SetI2cWrite4
* Arthur: Venom
* Purpose: CLI handler to burst-write 4 bytes (big-endian u32) via GPDMA1 Ch1 TX
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: set i2c write4 <addr7> <reg> <u32_hex> (e.g. 0x20000500)
**********************************************************************************/
void Cmd_SetI2cWrite4(unsigned argc, char *const argv[]);

/******************************************************************************
* Function : Cmd_SetI2cSpeed
* Arthur: Venom
* Purpose: CLI handler to switch I2C2 Master SCL frequency (100, 400, or 1000 kHz)
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: set i2c speed <100|400|1000>
**********************************************************************************/
void Cmd_SetI2cSpeed(unsigned argc, char *const argv[]);

/******************************************************************************
* Function : Cmd_SetI2cRecover
* Arthur: Venom
* Purpose: CLI handler to trigger manual 9-clock GPIO Bus Recovery on I2C2 (PB10/PB12)
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: set i2c recover
**********************************************************************************/
void Cmd_SetI2cRecover(unsigned argc, char *const argv[]);

#ifdef __cplusplus
}
#endif

#endif /* I2C_CMD_H */
