/**
  ******************************************************************************
  * @file    i2c_cmd.c
  * @brief   CLI diagnostic commands for I2C2 Master (PB10 SCL / PB12 SDA)
  *          Provides scan, register read/write, speed switching, and Bus Recovery
  *          for Laser Driver and TEC hardware bring-up.
  ******************************************************************************
  */
#include "i2c_cmd.h"
#include "platform_i2c.h"
#include "platform_log.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#define I2C_CLI_TIMEOUT_MS      50U
#define I2C_CLI_SCAN_TIMEOUT_MS 5U
#define I2C_CLI_MAX_READ_LEN    32U

/******************************************************************************
* Function : i2c_cmd_parse_u32
* Arthur: Venom
* Purpose: Strictly parse a decimal or 0x-hex unsigned integer token within [min_v, max_v]
* parameter: const char *str, uint32_t min_v, uint32_t max_v, uint32_t *out -> bool
* memo: Rejects empty strings, negative values, and trailing garbage characters
**********************************************************************************/
static bool i2c_cmd_parse_u32(const char *str, uint32_t min_v, uint32_t max_v, uint32_t *out)
{
    if ((str == NULL) || (str[0] == '\0') || (str[0] == '-') || (out == NULL)) {
        return false;
    }
    char *end = NULL;
    unsigned long val = strtoul(str, &end, 0);
    if ((end == str) || (*end != '\0') || (val < min_v) || (val > max_v)) {
        return false;
    }
    *out = (uint32_t)val;
    return true;
}

/******************************************************************************
* Function : i2c_cmd_speed_name
* Arthur: Venom
* Purpose: Convert I2cSpeed_t enum into display string for CLI status readout
* parameter: I2cSpeed_t speed -> const char *
* memo: None
**********************************************************************************/
static const char *i2c_cmd_speed_name(I2cSpeed_t speed)
{
    switch (speed) {
    case I2C_SPEED_100KHZ: return "100 kHz (Standard)";
    case I2C_SPEED_400KHZ: return "400 kHz (Fast)";
    case I2C_SPEED_1MHZ:   return "1 MHz (Fast+)";
    default:               return "UNKNOWN";
    }
}

/******************************************************************************
* Function : Cmd_GetI2cStatus
* Arthur: Venom
* Purpose: CLI handler to display I2C2 Master speed, PB10/PB12 line state, and transfer counters
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: get i2c status
**********************************************************************************/
void Cmd_GetI2cStatus(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;

    I2cStats_t st;
    if (!i2c_get_stats(&st)) {
        debug_printf("[I2C2] failed to read stats\r\n");
        return;
    }

    debug_printf("\r\n=== I2C2 Master Status (Option A: Laser Driver / TEC) ===\r\n");
    debug_printf("  Initialized   : %s (Ready: %s)\r\n",
                 st.initialized ? "YES" : "NO",
                 i2c_is_ready() ? "YES" : "NO");
    debug_printf("  Pin Mapping   : PB10 (SCL, CN10-25/D6), PB12 (SDA, CN10-16) [AF4_I2C2]\r\n");
    debug_printf("  Line Levels   : SCL=%s, SDA=%s\r\n",
                 st.scl_high ? "HIGH" : "LOW (!)",
                 st.sda_high ? "HIGH" : "LOW (!)");
    debug_printf("  Bus Speed     : %s (Kernel Clock: HSI 64 MHz)\r\n", i2c_cmd_speed_name(st.speed));
    debug_printf("  GPDMA Channels: GPDMA1 Ch1 (TX Req 16), Ch2 (RX Req 15) [>=4B DMA, <4B IT]\r\n");
    debug_printf("  TX / RX OK    : %lu / %lu (DMA: %lu, IT: %lu)\r\n",
                 (unsigned long)st.tx_count, (unsigned long)st.rx_count,
                 (unsigned long)st.dma_xfer_count, (unsigned long)st.it_xfer_count);
    debug_printf("  Errors        : NACK=%lu, Timeout=%lu, BusErr=%lu, Recoveries=%lu\r\n",
                 (unsigned long)st.nack_count, (unsigned long)st.timeout_count,
                 (unsigned long)st.bus_err_count, (unsigned long)st.recovery_count);
    debug_printf("  Last HAL Err  : 0x%08lX\r\n", (unsigned long)st.last_hal_error);
    debug_printf("=========================================================\r\n");
}

/******************************************************************************
* Function : Cmd_GetI2cScan
* Arthur: Venom
* Purpose: CLI handler to scan 7-bit I2C addresses (0x08..0x77) on I2C2 Master bus
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: get i2c scan
**********************************************************************************/
void Cmd_GetI2cScan(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;

    debug_printf("\r\n[I2C2] Scanning 7-bit bus addresses 0x08..0x77 (PB10/PB12)...\r\n");
    debug_printf("     0  1  2  3  4  5  6  7  8  9  a  b  c  d  e  f\r\n");

    uint32_t found = 0U;
    for (uint8_t row = 0U; row < 8U; ++row) {
        debug_printf("%02x: ", (unsigned)(row << 4U));
        for (uint8_t col = 0U; col < 16U; ++col) {
            uint8_t addr = (uint8_t)((row << 4U) | col);
            if ((addr < 0x08U) || (addr > 0x77U)) {
                debug_printf("   ");
                continue;
            }
            I2cStatus_t st = i2c_is_device_ready(addr, 1U, I2C_CLI_SCAN_TIMEOUT_MS);
            if (st == I2C_STATUS_OK) {
                debug_printf("%02X ", (unsigned)addr);
                found++;
            } else {
                debug_printf("-- ");
            }
        }
        debug_printf("\r\n");
    }
    debug_printf("[I2C2] Scan complete: %lu device(s) found.\r\n", (unsigned long)found);
}

/******************************************************************************
* Function : Cmd_GetI2cRead
* Arthur: Venom
* Purpose: CLI handler to read 1..32 bytes from an I2C2 slave register (8-bit or 16-bit reg addr)
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: get i2c read <addr7> <reg> <len>
**********************************************************************************/
void Cmd_GetI2cRead(unsigned argc, char *const argv[])
{
    uint32_t addr = 0U;
    uint32_t reg  = 0U;
    uint32_t len  = 0U;

    if ((argc < 3U) ||
        !i2c_cmd_parse_u32(argv[0], 0x08U, 0x77U, &addr) ||
        !i2c_cmd_parse_u32(argv[1], 0x00U, 0xFFFFU, &reg) ||
        !i2c_cmd_parse_u32(argv[2], 1U, I2C_CLI_MAX_READ_LEN, &len)) {
        debug_printf("[I2C2] Usage: get i2c read <addr7:0x08..0x77> <reg:0x00..0xFFFF> <len:1..32>\r\n");
        return;
    }

    uint8_t buf[I2C_CLI_MAX_READ_LEN] = {0};
    I2cRegAddrSize_t addr_sz = (reg > 0xFFU) ? I2C_REG_ADDR_16BIT : I2C_REG_ADDR_8BIT;
    I2cStatus_t st = i2c_mem_read((uint8_t)addr, (uint16_t)reg, addr_sz,
                                  buf, (size_t)len, I2C_CLI_TIMEOUT_MS);
    if (st != I2C_STATUS_OK) {
        debug_printf("[I2C2] READ 0x%02X reg=0x%02lX len=%lu FAILED (%s)\r\n",
                     (unsigned)addr, (unsigned long)reg, (unsigned long)len, i2c_status_to_str(st));
        return;
    }

    debug_printf("[I2C2] READ 0x%02X reg=0x%02lX (%luB):",
                 (unsigned)addr, (unsigned long)reg, (unsigned long)len);
    for (uint32_t i = 0U; i < len; ++i) {
        debug_printf(" %02X", (unsigned)buf[i]);
    }
    debug_printf("\r\n");
}

/******************************************************************************
* Function : Cmd_SetI2cWrite
* Arthur: Venom
* Purpose: CLI handler to write 1 byte to an I2C2 slave register (8-bit or 16-bit reg addr)
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: set i2c write <addr7> <reg> <val>
**********************************************************************************/
void Cmd_SetI2cWrite(unsigned argc, char *const argv[])
{
    uint32_t addr = 0U;
    uint32_t reg  = 0U;
    uint32_t val  = 0U;

    if ((argc < 3U) ||
        !i2c_cmd_parse_u32(argv[0], 0x08U, 0x77U, &addr) ||
        !i2c_cmd_parse_u32(argv[1], 0x00U, 0xFFFFU, &reg) ||
        !i2c_cmd_parse_u32(argv[2], 0x00U, 0xFFU, &val)) {
        debug_printf("[I2C2] Usage: set i2c write <addr7:0x08..0x77> <reg:0x00..0xFFFF> <val:0x00..0xFF>\r\n");
        return;
    }

    uint8_t byte = (uint8_t)val;
    I2cRegAddrSize_t addr_sz = (reg > 0xFFU) ? I2C_REG_ADDR_16BIT : I2C_REG_ADDR_8BIT;
    I2cStatus_t st = i2c_mem_write((uint8_t)addr, (uint16_t)reg, addr_sz,
                                   &byte, 1U, I2C_CLI_TIMEOUT_MS);
    if (st != I2C_STATUS_OK) {
        debug_printf("[I2C2] WRITE 0x%02X reg=0x%02lX val=0x%02X FAILED (%s)\r\n",
                     (unsigned)addr, (unsigned long)reg, (unsigned)byte, i2c_status_to_str(st));
        return;
    }

    debug_printf("[I2C2] WRITE 0x%02X reg=0x%02lX val=0x%02X OK\r\n",
                 (unsigned)addr, (unsigned long)reg, (unsigned)byte);
}

/******************************************************************************
* Function : Cmd_SetI2cWrite4
* Arthur: Venom
* Purpose: CLI handler to burst-write 4 bytes (big-endian u32) via GPDMA1 Ch1 TX
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: set i2c write4 <addr7> <reg> <u32_hex> (e.g. 0x20000500 -> 20 00 05 00)
**********************************************************************************/
void Cmd_SetI2cWrite4(unsigned argc, char *const argv[])
{
    uint32_t addr = 0U;
    uint32_t reg  = 0U;
    uint32_t word = 0U;

    if ((argc < 3U) ||
        !i2c_cmd_parse_u32(argv[0], 0x08U, 0x77U, &addr) ||
        !i2c_cmd_parse_u32(argv[1], 0x00U, 0xFFFFU, &reg) ||
        !i2c_cmd_parse_u32(argv[2], 0x00U, 0xFFFFFFFFUL, &word)) {
        debug_printf("[I2C2] Usage: set i2c write4 <addr7:0x08..0x77> <reg:0x00..0xFFFF> <u32:0x00000000..0xFFFFFFFF>\r\n");
        return;
    }

    uint8_t buf[4];
    buf[0] = (uint8_t)((word >> 24U) & 0xFFU);
    buf[1] = (uint8_t)((word >> 16U) & 0xFFU);
    buf[2] = (uint8_t)((word >> 8U)  & 0xFFU);
    buf[3] = (uint8_t)(word & 0xFFU);

    I2cRegAddrSize_t addr_sz = (reg > 0xFFU) ? I2C_REG_ADDR_16BIT : I2C_REG_ADDR_8BIT;
    /* 4-byte transfer (>= PLATFORM_I2C_DMA_MIN_BYTES) exercises GPDMA1 Channel 1 TX */
    I2cStatus_t st = i2c_mem_write((uint8_t)addr, (uint16_t)reg, addr_sz,
                                   buf, sizeof(buf), I2C_CLI_TIMEOUT_MS);
    if (st != I2C_STATUS_OK) {
        debug_printf("[I2C2] WRITE4 0x%02X reg=0x%02lX (4B) FAILED (%s)\r\n",
                     (unsigned)addr, (unsigned long)reg, i2c_status_to_str(st));
        return;
    }

    debug_printf("[I2C2] WRITE4 0x%02X reg=0x%02lX (4B): %02X %02X %02X %02X OK\r\n",
                 (unsigned)addr, (unsigned long)reg,
                 (unsigned)buf[0], (unsigned)buf[1], (unsigned)buf[2], (unsigned)buf[3]);
}

/******************************************************************************
* Function : Cmd_SetI2cSpeed
* Arthur: Venom
* Purpose: CLI handler to switch I2C2 Master SCL frequency (100, 400, or 1000 kHz)
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: set i2c speed <100|400|1000>
**********************************************************************************/
void Cmd_SetI2cSpeed(unsigned argc, char *const argv[])
{
    uint32_t khz = 0U;
    if ((argc < 1U) || !i2c_cmd_parse_u32(argv[0], 100U, 1000U, &khz)) {
        debug_printf("[I2C2] Usage: set i2c speed <100|400|1000>\r\n");
        return;
    }

    I2cSpeed_t speed;
    if (khz == 100U) {
        speed = I2C_SPEED_100KHZ;
    } else if (khz == 400U) {
        speed = I2C_SPEED_400KHZ;
    } else if (khz == 1000U) {
        speed = I2C_SPEED_1MHZ;
    } else {
        debug_printf("[I2C2] Unsupported speed %lu kHz. Valid: 100, 400, 1000\r\n",
                     (unsigned long)khz);
        return;
    }

    I2cStatus_t st = i2c_set_speed(speed);
    debug_printf("[I2C2] Speed -> %s: %s\r\n", i2c_cmd_speed_name(speed), i2c_status_to_str(st));
}

/******************************************************************************
* Function : Cmd_SetI2cRecover
* Arthur: Venom
* Purpose: CLI handler to trigger manual 9-clock GPIO Bus Recovery on I2C2 (PB10/PB12)
* parameter: unsigned argc, char *const argv[] -> void
* memo: Usage: set i2c recover
**********************************************************************************/
void Cmd_SetI2cRecover(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;

    I2cStatus_t st = i2c_bus_recover();
    I2cStats_t stats;
    (void)i2c_get_stats(&stats);

    debug_printf("[I2C2] Bus Recovery: %s (SCL=%s, SDA=%s, total=%lu)\r\n",
                 i2c_status_to_str(st),
                 stats.scl_high ? "HIGH" : "LOW (!)",
                 stats.sda_high ? "HIGH" : "LOW (!)",
                 (unsigned long)stats.recovery_count);
}
