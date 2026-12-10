#include "command_parser.h"
#include "system_cmd.h"
#include "elsfp_all_cmd.h"
#include "msm_cmd.h"
#include "laser_cmd.h"
#include "thermal_cmd.h"
#include "i2c_cmd.h"
#include "platform_log.h"
#include "bsp_bank_swap.h"
#include "bsp_mode_switch.h"
#include "bsp_i3c_gpdma.h"
#include "bsp_i2c_slave.h"
#include "cmis_regmap.h"
#include "stm32h5xx_hal.h"
#if CONFIG_ENABLE_MOCK_SIM
#include "mock_cmd.h"
#endif
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define COMMAND_ARGS_MAX 8U
#define CMD_PATH_LENGTH 3U
/* Single Cmd Task caller; static storage avoids large stack allocations. */
static char command_buffer[COMMAND_LINE_MAX + 1U];
static char *arguments[COMMAND_ARGS_MAX];

/* Handlers receive only the value arguments after verb/target/field. */
typedef void (*CmdHandler_t)(unsigned argc, char *const argv[]);
typedef struct {
    const char *verb;
    const char *target;
    const char *field;
    unsigned value_count;
    CmdHandler_t handler;
    const char *value_usage;
    const char *description;
} CmdEntry_t;

static void Cmd_GetSystemStatus(unsigned argc, char *const argv[]);
static void Cmd_GetElsfpStatus(unsigned argc, char *const argv[]);
/******************************************************************************
* Function : Cmd_GetBankStatus
* Arthur: Venom
* Purpose: CLI handler prototype to display current Flash Bank status and hardware swap bit
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_GetBankStatus(unsigned argc, char *const argv[]);
/******************************************************************************
* Function : Cmd_SetBankSwap
* Arthur: Venom
* Purpose: CLI handler prototype to trigger hardware Flash Bank swap and system reboot
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_SetBankSwap(unsigned argc, char *const argv[]);
/******************************************************************************
* Function : Cmd_GetClockStatus
* Arthur: Venom
* Purpose: CLI handler prototype to display current system clock tree frequencies
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_GetClockStatus(unsigned argc, char *const argv[]);
/******************************************************************************
* Function : Cmd_GetI3cStatus
* Arthur: Venom
* Purpose: CLI handler prototype to display current MIPI I3C and Legacy I2C subsystem status
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_GetI3cStatus(unsigned argc, char *const argv[]);
/******************************************************************************
* Function : Cmd_SetBusMode
* Arthur: Venom
* Purpose: CLI handler prototype to switch between MIPI I3C and Legacy I2C bus modes
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_SetBusMode(unsigned argc, char *const argv[]);
/******************************************************************************
* Function : Cmd_GetCmisTelemetry
* Arthur: Venom
* Purpose: CLI handler prototype to display live CMIS 5.4 module telemetry and lane measurements
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_GetCmisTelemetry(unsigned argc, char *const argv[]);
/******************************************************************************
* Function : Cmd_GetCmisPage
* Arthur: Venom
* Purpose: CLI handler prototype to dump 128B CMIS memory page or 256B active shadow window
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_GetCmisPage(unsigned argc, char *const argv[]);


/* Add one row + one handler. Dispatch and help both use this table.
 * For setters, value_count counts arguments AFTER the three-word path;
 * value_usage describes them, e.g. "<mW>". Validate values in the handler. */
static const CmdEntry_t commands[] = {
    /* ==================== System Monitor ==================== */
    { "get", "system", "status", 0U, Cmd_GetSystemStatus, "", "Show all MCU status and stack watermarks" },
    { "get", "system", "version", 0U, Cmd_GetSystemVersion, "", "Show firmware version and build ID" },

    /* ==================== Flash Dual Bank ==================== */
    { "get", "bank", "status", 0U, Cmd_GetBankStatus, "", "Show active bank and swap configuration" },
    { "set", "bank", "swap", 0U, Cmd_SetBankSwap, "", "Execute hardware Bank swap and reboot" },
    { "flash", "bank", "swap", 0U, Cmd_SetBankSwap, "", "Alias: Execute hardware Bank swap and reboot" },

    /* ==================== Clock & Bus Mode ==================== */
    { "get", "clock", "status", 0U, Cmd_GetClockStatus, "", "Show SYSCLK, HCLK, and PCLK frequencies" },
    { "get", "i3c", "status", 0U, Cmd_GetI3cStatus, "", "Show MIPI I3C/I2C dynamic address and bus status" },
    { "set", "bus", "mode", 1U, Cmd_SetBusMode, "<i3c|i2c>", "Switch PB6/PB7 bus mode (I3C or I2C)" },

    /* ==================== I2C2 Master (Laser Driver / TEC) ==================== */
    { "get", "i2c", "status", 0U, Cmd_GetI2cStatus, "", "Show I2C2 Master (PB10/PB12) status and counters" },
    { "get", "i2c", "scan", 0U, Cmd_GetI2cScan, "", "Scan 7-bit I2C addresses (0x08..0x77) on I2C2" },
    { "get", "i2c", "read", 3U, Cmd_GetI2cRead, "<addr> <reg> <len>", "Read 1..32 bytes from I2C2 slave register" },
    { "set", "i2c", "write", 3U, Cmd_SetI2cWrite, "<addr> <reg> <val>", "Write 1 byte to I2C2 slave register" },
    { "set", "i2c", "write4", 3U, Cmd_SetI2cWrite4, "<addr> <reg> <u32>", "Burst-write 4 bytes via GPDMA1 TX (big-endian)" },
    { "set", "i2c", "speed", 1U, Cmd_SetI2cSpeed, "<100|400|1000>", "Set I2C2 Master SCL speed in kHz" },
    { "set", "i2c", "recover", 0U, Cmd_SetI2cRecover, "", "Execute 9-clock GPIO Bus Recovery on PB10/PB12" },

    /* ==================== CMIS 5.4 Diagnostic ==================== */
    { "get", "cmis", "telemetry", 0U, Cmd_GetCmisTelemetry, "", "Show CMIS 5.4 live telemetry and laser channels" },
    { "get", "cmis", "page", 1U, Cmd_GetCmisPage, "<0|00|01|02|10|9f|all>", "Dump CMIS 128B page or full 256B shadow window" },

    /* Verb   Target   Field     Values  Handler             Value help  Description */
    /* ==================== ELSFP Status ==================== */
	{ "get", "elsfp", "status", 0U,     Cmd_GetElsfpStatus,  "",         "Show module, telemetry and faults" },
    /* ================== Thermal Telemetry ================== */
    { "get", "tec", "temperature", 1U, Cmd_GetTecTemperature, "<1|2>", "Read one TEC temperature" },
    { "get", "tec", "current", 1U, Cmd_GetTecCurrent, "<1|2>", "Read one TEC current" },
    { "get", "module", "temperature", 0U, Cmd_GetModuleTemperature, "", "Read module temperature" },
    { "get", "ddm", "status", 0U, Cmd_GetDdmStatus, "", "Show DDM alarm and warning bits" },
    { "set", "tec", "temperature", 2U, Cmd_SetTecTemperature, "<1|2> <mdegC>", "Publish one TEC temperature" },
    { "set", "tec", "current", 2U, Cmd_SetTecCurrent, "<1|2> <mA>", "Publish one TEC current" },
    { "set", "module", "temperature", 1U, Cmd_SetModuleTemperature, "<mdegC>", "Publish module temperature" },
    /* ===================== MSM Control ==================== */
	{ "get", "msm",   "status", 0U,     Cmd_GetMsmStatus,    "",         "Show current module state" },
    { "get", "msm", "reset", 0U, Cmd_GetMsmReset, "", "Show software reset signal" },
    { "get", "msm", "lowpower", 0U, Cmd_GetMsmLowPower, "", "Show Host LowPwrS signal" },
    { "get", "msm", "fault", 0U, Cmd_GetMsmFault, "", "Show Safety fault signal" },
    { "set", "msm", "state", 1U, Cmd_SetMsmState, "<0..7>", "Select MSM test state" },
    { "set", "msm", "reset", 1U, Cmd_SetMsmReset, "<0|1>", "Set MSM software reset signal" },
    { "set", "msm", "lowpower", 1U, Cmd_SetMsmLowPower, "<0|1>", "Set Host LowPwrS signal" },
    { "set", "msm", "fault", 1U, Cmd_SetMsmFault, "<0|1>", "Set Safety fault signal" },
    /* ===================== Laser Control ==================== */
	{ "get", "laser", "status", 1U, Cmd_GetLaserStatus, "", "Show measured laser telemetry" },
    { "set", "laser", "enable", 2U, Cmd_SetLaserEnable, "<0|1>", "Store requested laser disable/enable" },
    { "set", "laser", "bias", 2U, Cmd_SetLaserBias, "<uA>", "Store requested bias current" },
    { "set", "laser", "power", 2U, Cmd_SetLaserPower, "<uW>", "Store requested optical power target" },
    { "set", "laser", "apc", 2U, Cmd_SetLaserApc, "<0|1>", "Store requested APC disable/enable" },
#if CONFIG_ENABLE_MOCK_SIM
    /* ==================== Mock Physical Simulation & Fault Injection ==================== */
    { "get", "mock", "status", 0U, Cmd_GetMockStatus, "", "Show mock simulation status and injection states" },
    { "set", "mock", "temp", 1U, Cmd_SetMockTemp, "<mdegC>", "Inject forced TEC temperature (e.g. 55000 for 55.0 C, 0 to clear)" },
    { "set", "mock", "fault", 1U, Cmd_SetMockFault, "<1|0|laser|tec>", "Inject or clear intentional safety fault" },
    { "set", "mock", "reset", 0U, Cmd_SetMockReset, "", "Reset mock simulation to nominal defaults" },
#endif
};
#define CMD_COUNT (sizeof(commands) / sizeof(commands[0]))

static const char *PathWord(const CmdEntry_t *entry, unsigned index)
{
    return index==0U ? entry->verb : index==1U ? entry->target : entry->field;
}

static bool Matches(const CmdEntry_t *entry, unsigned count, char *const words[])
{
    for (unsigned i=0U; i<count; ++i) {
        if (strcmp(PathWord(entry,i),words[i])!=0) { return false; }
    }
    return true;
}

static bool HasVerb(const char *verb)
{
    for (unsigned i=0U; i<CMD_COUNT; ++i) {
        if (strcmp(commands[i].verb,verb)==0) { return true; }
    }
    return false;
}

static void PrintUsage(const CmdEntry_t *entry)
{
    if (strcmp(entry->target,"laser")==0) {
        debug_printf("  %s laser <1..8|all> %s%s%s  %s\r\n",entry->verb,entry->field,
                     entry->value_usage[0]!='\0' ? " " : "",entry->value_usage,entry->description);
        return;
    }
    debug_printf("  %s %s %s%s%s  %s\r\n",entry->verb,entry->target,entry->field,
                 entry->value_count!=0U ? " " : "",entry->value_usage,entry->description);
}

/* Show only the next level; never execute a handler from help. */
static void ShowHelp(unsigned count, char *const words[])
{
    if (count==0U) {
        debug_printf("Commands:\r\n  help  Show command help\r\n");
        for (unsigned i=0U; i<CMD_COUNT; ++i) {
            bool seen=false;
            for (unsigned j=0U; j<i; ++j) {
                if (strcmp(commands[j].verb,commands[i].verb)==0) { seen=true; break; }
            }
            if (!seen) { debug_printf("  %s\r\n",commands[i].verb); }
        }
        if (!HasVerb("set")) { debug_printf("  set   Change settings (not available yet)\r\n"); }
        debug_printf("Usage: help <command>\r\n");
        return;
    }
    if (strcmp(words[0],"set")==0 && !HasVerb("set")) {
        debug_printf("[CMD] No settings available; no setting changed\r\n");
        return;
    }
    if (count>CMD_PATH_LENGTH || !HasVerb(words[0])) {
        debug_printf("[CMD] usage: help | help <command> [target] [field]\r\n");
        return;
    }
    bool found=false;
    if (count==1U) { debug_printf("Targets:\r\n"); }
    for (unsigned i=0U; i<CMD_COUNT; ++i) {
        if (!Matches(&commands[i],count,words)) { continue; }
        found=true;
        if (count==1U) {
            bool seen=false;
            for (unsigned j=0U; j<i; ++j) {
                if (Matches(&commands[j],1U,words) && strcmp(commands[j].target,commands[i].target)==0) {
                    seen=true; break;
                }
            }
            if (!seen) { debug_printf("  %s\r\n",commands[i].target); }
        } else { PrintUsage(&commands[i]); }
    }
    if (!found) {
        if (count==2U) { debug_printf("[CMD] unknown %s target: %s\r\n",words[0],words[1]); }
        else { debug_printf("[CMD] usage: help <command> <target> [field]\r\n"); }
        ShowHelp(count-1U,words);
    } else if (count==1U) { debug_printf("Usage: help %s <target>\r\n",words[0]); }
}

static void Dispatch(unsigned argc, char *const argv[])
{
    if (strcmp(argv[0],"help")==0) { ShowHelp(argc-1U,argv+1); return; }
    if (strcmp(argv[0],"set")==0 && !HasVerb("set")) { ShowHelp(1U,argv); return; }
    if (!HasVerb(argv[0])) {
        debug_printf("[CMD] unknown command: %s (type help)\r\n",argv[0]);
        return;
    }
    /* Laser syntax: verb laser lane field [value]. Normalize for table matching. */
    if (argc>=2U && strcmp(argv[1],"laser")==0) {
        if (argc<4U) { ShowHelp(2U,argv); return; }
        char *normalized[COMMAND_ARGS_MAX];
        normalized[0]=argv[0]; normalized[1]=argv[1]; normalized[2]=argv[3];
        normalized[3]=argv[2];
        for (unsigned i=4U; i<argc; ++i) { normalized[i]=argv[i]; }
        for (unsigned i=0U; i<CMD_COUNT; ++i) {
            const CmdEntry_t *entry=&commands[i];
            if (!Matches(entry,CMD_PATH_LENGTH,normalized)) { continue; }
            if (argc-CMD_PATH_LENGTH!=entry->value_count) {
                debug_printf("[CMD] invalid %s arguments\r\n",argv[0]);PrintUsage(entry);return;
            }
            entry->handler(argc-CMD_PATH_LENGTH,normalized+CMD_PATH_LENGTH);
            return;
        }
        debug_printf("[CMD] invalid laser command\r\n");ShowHelp(2U,argv);return;
    }
    if (argc<CMD_PATH_LENGTH) { ShowHelp(argc,argv); return; }
    for (unsigned i=0U; i<CMD_COUNT; ++i) {
        const CmdEntry_t *entry=&commands[i];
        if (!Matches(entry,CMD_PATH_LENGTH,argv)) { continue; }
        if (argc-CMD_PATH_LENGTH!=entry->value_count) {
            debug_printf("[CMD] invalid %s arguments\r\n",argv[0]);
            PrintUsage(entry);
            return;
        }
        entry->handler(argc-CMD_PATH_LENGTH,argv+CMD_PATH_LENGTH);
        return;
    }
    debug_printf("[CMD] invalid %s arguments\r\n",argv[0]);
    ShowHelp(2U,argv);
}

static void Cmd_GetSystemStatus(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    SystemCmd_Status();
}

static void Cmd_GetElsfpStatus(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    ElsfpAllCmd_Status();
}

/**
 * @brief  CLI handler to display current Dual-Bank Flash status.
 * @note   [GiS Dual-Bank Feature]:
 *         Queries active CPU execution bank (mapped to 0x0800_0000) and inactive
 *         background staging bank (mapped to 0x0804_0000), as well as hardware
 *         Option Status register (FLASH_OPTSR_CUR).
 * @param  argc Argument count (unused)
 * @param  argv Argument array (unused)
 */
/******************************************************************************
* Function : Cmd_GetBankStatus
* Arthur: Venom
* Purpose: CLI handler to display current Flash Bank status and hardware swap bit
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_GetBankStatus(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    const uint32_t active = BSP_BankSwap_GetActiveBank();
    const uint32_t inactive = BSP_BankSwap_GetInactiveBank();
    const bool swapped = BSP_BankSwap_IsSwapped();

    debug_printf("\r\n=== STM32H533 Dual-Bank Flash Status ===\r\n");
    debug_printf("  Active Execution Bank  : Bank %lu (Mapped @ 0x08000000)\r\n", (unsigned long)active);
    debug_printf("  Inactive Staging Bank  : Bank %lu (Mapped @ 0x08040000)\r\n", (unsigned long)inactive);
    debug_printf("  Hardware SWAP_BANK Bit : %u (%s)\r\n",
                 swapped ? 1U : 0U,
                 swapped ? "Bank 2 Active (Swapped)" : "Bank 1 Active (Default)");
    debug_printf("  FLASH_OPTSR_CUR Raw    : 0x%08lX\r\n", (unsigned long)FLASH->OPTSR_CUR);
    debug_printf("========================================\r\n");
}

/**
 * @brief  CLI handler to initiate hardware Option Byte Bank Swap.
 * @note   [GiS Dual-Bank Feature]:
 *         Calls BSP_BankSwap_ToggleAndReboot() to invert FLASH_OPTSR_SWAP_BANK and
 *         reload option bytes, causing an immediate hardware reset into the other bank.
 * @param  argc Argument count (unused)
 * @param  argv Argument array (unused)
 */
/******************************************************************************
* Function : Cmd_SetBankSwap
* Arthur: Venom
* Purpose: CLI handler to trigger hardware Flash Bank swap and system reboot
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_SetBankSwap(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    const uint32_t current_bank = BSP_BankSwap_GetActiveBank();
    const uint32_t target_bank  = BSP_BankSwap_GetInactiveBank();

    debug_printf("[CMD] Requesting Bank Swap: Bank %lu -> Bank %lu...\r\n",
                 (unsigned long)current_bank, (unsigned long)target_bank);
    debug_printf("[CMD] Reloading Option Bytes and triggering hardware reboot...\r\n");

    /* Flush serial transmission buffer so user receives full confirmation before reset */
    (void)fflush(stdout);

    HAL_StatusTypeDef status = BSP_BankSwap_ToggleAndReboot();
    /* If execution reaches here, swap failed */
    debug_printf("[CMD] Bank swap failed with HAL error: %d\r\n", (int)status);
}

/**
 * @brief  CLI handler to display current MCU clock tree frequencies.
 * @note   Verifies that Cortex-M33 is running at 250MHz (VOS0 Overdrive)
 *         and that APB1/2/3 peripheral buses are running at expected rates.
 */
/******************************************************************************
* Function : Cmd_GetClockStatus
* Arthur: Venom
* Purpose: CLI handler to display current system clock tree frequencies (SYSCLK, HCLK, PCLK)
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_GetClockStatus(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    debug_printf("\r\n=== STM32H533 Clock Tree Frequencies ===\r\n");
    debug_printf("  SYSCLK : %lu Hz (%lu MHz)\r\n",
                 (unsigned long)HAL_RCC_GetSysClockFreq(),
                 (unsigned long)(HAL_RCC_GetSysClockFreq() / 1000000UL));
    debug_printf("  HCLK   : %lu Hz (%lu MHz)\r\n",
                 (unsigned long)HAL_RCC_GetHCLKFreq(),
                 (unsigned long)(HAL_RCC_GetHCLKFreq() / 1000000UL));
    debug_printf("  PCLK1  : %lu Hz (%lu MHz) [I3C1 / I2C1 Kernel Clock]\r\n",
                 (unsigned long)HAL_RCC_GetPCLK1Freq(),
                 (unsigned long)(HAL_RCC_GetPCLK1Freq() / 1000000UL));
    debug_printf("  PCLK2  : %lu Hz (%lu MHz)\r\n",
                 (unsigned long)HAL_RCC_GetPCLK2Freq(),
                 (unsigned long)(HAL_RCC_GetPCLK2Freq() / 1000000UL));
    debug_printf("  PCLK3  : %lu Hz (%lu MHz)\r\n",
                 (unsigned long)HAL_RCC_GetPCLK3Freq(),
                 (unsigned long)(HAL_RCC_GetPCLK3Freq() / 1000000UL));
    debug_printf("========================================\r\n");
}

/**
 * @brief  CLI handler to display current MIPI I3C and Legacy I2C subsystem status.
 * @note   Shows current physical bus mode, assigned dynamic address, and transfer statistics.
 */
/******************************************************************************
* Function : Cmd_GetI3cStatus
* Arthur: Venom
* Purpose: CLI handler to display current MIPI I3C and Legacy I2C subsystem status
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_GetI3cStatus(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    const bus_mode_t mode = bsp_mode_switch_get_current_mode();
    debug_printf("\r\n=== MIPI I3C / Legacy I2C Subsystem Status ===\r\n");
    debug_printf("  Active Physical Mode : %s\r\n",
                 (mode == BUS_MODE_I3C) ? "MIPI I3C Target (AF3_I3C1)" : "Legacy I2C Slave (AF4_I2C1)");
    debug_printf("  Shared Pin Mapping   : PB6 (SCL), PB7 (SDA) [Zero-Jumper Handover]\r\n");
    if (mode == BUS_MODE_I3C) {
        const bool da_assigned = bsp_i3c_gpdma_is_da_assigned();
        const uint8_t da = bsp_i3c_gpdma_get_dynamic_address();
        debug_printf("  I3C Dynamic Address  : %s (0x%02X)\r\n",
                     da_assigned ? "ASSIGNED" : "UNASSIGNED", (unsigned)da);
        debug_printf("  Static Target Address: 0x50\r\n");
        debug_printf("  Max SDR Push-Pull    : 3.0 MHz (DuPont Wire Boundary)\r\n");
        debug_printf("  GPDMA Acceleration   : Enabled (GPDMA1 Channel 0, TX FIFO 16B Preload)\r\n");
    } else {
        debug_printf("  I2C Slave Address    : 0x50 (7-bit CMIS Standard)\r\n");
        debug_printf("  Speed Limitation     : 400 kHz (Fast Mode Open-Drain)\r\n");
        debug_printf("  Bytes Received Total : %lu\r\n", (unsigned long)bsp_i2c_slave_get_rx_count());
        debug_printf("  Bytes Transmitted    : %lu\r\n", (unsigned long)bsp_i2c_slave_get_tx_count());
    }
    debug_printf("==============================================\r\n");
}

/**
 * @brief  CLI handler to switch between MIPI I3C and Legacy I2C bus modes.
 * @param  argc Argument count (must be >= 1)
 * @param  argv[0] "i3c" or "i2c"
 */
/******************************************************************************
* Function : Cmd_SetBusMode
* Arthur: Venom
* Purpose: CLI handler to switch between MIPI I3C and Legacy I2C bus modes
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_SetBusMode(unsigned argc, char *const argv[])
{
    if (argc < 1U || argv[0] == NULL) {
        debug_printf("[CMD] Usage: set bus mode <i3c|i2c>\r\n");
        return;
    }
    if (strcmp(argv[0], "i2c") == 0) {
        debug_printf("[CMD] Requesting bus mode switch to Legacy I2C1 (0x50)...\r\n");
        bsp_mode_switch_request_i2c();
    } else if (strcmp(argv[0], "i3c") == 0) {
        debug_printf("[CMD] Requesting bus mode switch to MIPI I3C1...\r\n");
        bsp_mode_switch_request_i3c();
    } else {
        debug_printf("[CMD] Unknown mode: '%s'. Options: <i3c|i2c>\r\n", argv[0]);
    }
}

/******************************************************************************
* Function : Cmd_GetCmisTelemetry
* Arthur: Venom
* Purpose: CLI handler to display live CMIS 5.4 module telemetry and lane measurements
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_GetCmisTelemetry(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    uint8_t *shadow = cmis_regmap_get_shadow_window();
    uint8_t active_mask = cmis_regmap_get_laser_active_mask();
    uint8_t txdis_mask = cmis_regmap_get_txdis_mask();
    cmis_module_state_t state = cmis_regmap_get_module_state();

    int16_t temp_raw = (int16_t)((shadow[CMIS_REG_TEMP_MSB] << 8) | shadow[CMIS_REG_TEMP_LSB]);
    float temp_c = (float)temp_raw / 256.0f;

    uint16_t vcc_raw = (uint16_t)((shadow[CMIS_REG_VCC_MSB] << 8) | shadow[CMIS_REG_VCC_LSB]);
    float vcc_v = (float)vcc_raw / 10000.0f;

    debug_printf("\r\n=== CMIS 5.4 Live Telemetry & Control ===\r\n");
    debug_printf("  Module State   : 0x%02X (%s)\r\n", (unsigned)state,
                 state == CMIS_MODULE_STATE_READY ? "READY" :
                 state == CMIS_MODULE_STATE_LOW_PWR ? "LOW_PWR" :
                 state == CMIS_MODULE_STATE_PWR_UP ? "PWR_UP" : "OTHER");
    debug_printf("  Module Temp    : %.2f C (Raw: 0x%04X)\r\n", temp_c, (unsigned)temp_raw);
    debug_printf("  Supply Vcc     : %.4f V (Raw: 0x%04X)\r\n", vcc_v, (unsigned)vcc_raw);
    debug_printf("  TxDisable Mask : 0x%02X (Page 02h Reg 0x82)\r\n", txdis_mask);
    debug_printf("  Laser Active   : 0x%02X (Lower Page Reg 0x1A)\r\n", active_mask);
    debug_printf("  Active Page    : 0x%02X\r\n", cmis_regmap_get_active_page());
    debug_printf("\r\n  Lane | Active | TxPower (0.1uW) | TxPower (mW) | TxBias (2uA) | TxBias (mA)\r\n");
    debug_printf("  -----+--------+-----------------+--------------+--------------+------------\r\n");

    for (uint8_t ch = 0; ch < 8; ch++) {
        uint16_t pwr_0_1uW = 0;
        uint16_t bias_2uA = 0;
        cmis_regmap_get_lane_telemetry(ch, &pwr_0_1uW, &bias_2uA);
        bool is_active = (active_mask & (1U << ch)) != 0;
        float pwr_mw = (float)pwr_0_1uW * 0.0001f;
        float bias_ma = (float)bias_2uA * 0.002f;

        debug_printf("   %u   |   %s  |      %5u      |    %6.3f    |     %5u    |   %6.2f\r\n",
                     (unsigned)ch,
                     is_active ? "ON " : "OFF",
                     (unsigned)pwr_0_1uW, pwr_mw,
                     (unsigned)bias_2uA, bias_ma);
    }
}

/******************************************************************************
* Function : Cmd_GetCmisPage
* Arthur: Venom
* Purpose: CLI handler to dump 128B CMIS memory page or 256B active shadow window
* parameter: unsigned argc, char *const argv[] -> void
* memo: None
**********************************************************************************/
static void Cmd_GetCmisPage(unsigned argc, char *const argv[])
{
    if (argc < 1U || argv[0] == NULL) {
        debug_printf("[CMD] Usage: get cmis page <0|00|01|02|10|9f|all>\r\n");
        return;
    }
    uint16_t page = 0xFFFF;
    if (strcmp(argv[0], "0") == 0 || strcmp(argv[0], "00h") == 0 || strcmp(argv[0], "lower") == 0) {
        page = 0x00;
    } else if (strcmp(argv[0], "00") == 0 || strcmp(argv[0], "p0") == 0 || strcmp(argv[0], "info") == 0) {
        page = 0x100;
    } else if (strcmp(argv[0], "01") == 0 || strcmp(argv[0], "1") == 0 || strcmp(argv[0], "caps") == 0) {
        page = 0x101;
    } else if (strcmp(argv[0], "02") == 0 || strcmp(argv[0], "2") == 0 || strcmp(argv[0], "ctrl") == 0) {
        page = 0x102;
    } else if (strcmp(argv[0], "10") == 0 || strcmp(argv[0], "16") == 0 || strcmp(argv[0], "lane") == 0) {
        page = 0x110;
    } else if (strcmp(argv[0], "9f") == 0 || strcmp(argv[0], "9F") == 0 || strcmp(argv[0], "cdb") == 0) {
        page = 0x19F;
    } else if (strcmp(argv[0], "all") == 0 || strcmp(argv[0], "shadow") == 0 || strcmp(argv[0], "256") == 0) {
        page = 0xFFFF;
    } else {
        unsigned long val = strtoul(argv[0], NULL, 0);
        if (val == 0) page = 0x00;
        else if (val == 0x100 || val == 0x00) page = 0x100;
        else if (val == 0x101 || val == 0x01) page = 0x101;
        else if (val == 0x102 || val == 0x02) page = 0x102;
        else if (val == 0x110 || val == 0x10) page = 0x110;
        else if (val == 0x19F || val == 0x9F) page = 0x19F;
        else page = 0xFFFF;
    }
    cmis_regmap_dump_page(page);
}

void CommandParser_Parse(const char *line)
{
    if (line==NULL) { debug_printf("[CMD] invalid input\r\n"); return; }
    unsigned length=0U;
    while (length<=COMMAND_LINE_MAX && line[length]!='\0') { ++length; }
    if (length>COMMAND_LINE_MAX) {
        debug_printf("[CMD] line too long (max %u)\r\n", (unsigned)COMMAND_LINE_MAX);
        return;
    }
    memcpy(command_buffer,line,length+1U);
    unsigned argc=0U;
    char *cursor=command_buffer;
    while (*cursor!='\0') {
        while (*cursor==' ' || *cursor=='\t') { ++cursor; }
        if (*cursor=='\0') { break; }
        if (argc==COMMAND_ARGS_MAX) {
            debug_printf("[CMD] too many arguments (max 8 tokens)\r\n");
            return;
        }
        arguments[argc++]=cursor;
        while (*cursor!='\0' && *cursor!=' ' && *cursor!='\t') {
            if ((unsigned char)*cursor<32U || (unsigned char)*cursor>126U) {
                debug_printf("[CMD] invalid character\r\n");
                return;
            }
            ++cursor;
        }
        if (*cursor!='\0') { *cursor++='\0'; }
    }
    if (argc!=0U) { Dispatch(argc,arguments); }
}
