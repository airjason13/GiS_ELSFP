#include "thermal_cmd.h"
#include "thermal_task.h"
#include "cmd_request.h"
#include "platform_log.h"
#include "shared_data.h"
#include <inttypes.h>

static bool ThermalCmd_ReadSnapshot(SharedSnapshot_t *snapshot)
{
    if (SharedData_GetSnapshot(snapshot)) { return true; }
    debug_printf("[CMD] shared data unavailable\r\n");
    return false;
}

static bool ThermalCmd_Available(const ThermalTelemetry_t *thermal, uint8_t flag)
{
    return (thermal->available_mask & flag) != 0U;
}

static bool ThermalCmd_ParseTecNumber(const char *text, uint8_t *index);

static void ThermalCmd_PrintTecTemperature(const ThermalTelemetry_t *thermal, uint8_t index)
{
    debug_printf("[CMD] TEC%u temperature=", (unsigned)index + 1U);
    if (ThermalCmd_Available(thermal, THERMAL_AVAILABLE_TEC_TEMPERATURE(index))) {
        debug_printf("%" PRId32 " mdegC", thermal->tec_temperature_mdegC[index]);
    } else {
        debug_printf("--");
    }
    debug_printf("\r\n");
}

static void ThermalCmd_PrintTecCurrent(const ThermalTelemetry_t *thermal, uint8_t index)
{
    debug_printf("[CMD] TEC%u current=", (unsigned)index + 1U);
    if (ThermalCmd_Available(thermal, THERMAL_AVAILABLE_TEC_CURRENT(index))) {
        debug_printf("%" PRId32 " mA", thermal->tec_current_mA[index]);
    } else {
        debug_printf("--");
    }
    debug_printf("\r\n");
}

static void ThermalCmd_PrintModuleTemperature(const ThermalTelemetry_t *thermal)
{
    if (ThermalCmd_Available(thermal, THERMAL_AVAILABLE_MODULE_TEMPERATURE)) {
        debug_printf("[CMD] Module temperature=%" PRId32 " mdegC\r\n",
                     thermal->module_temperature_mdegC);
    } else {
        debug_printf("[CMD] Module temperature=--\r\n");
    }
}

void Cmd_GetTecTemperature(unsigned argc, char *const argv[])
{
    uint8_t index;
    if (argc != 1U || !ThermalCmd_ParseTecNumber(argv[0], &index)) {
        debug_printf("[CMD] TEC number must be 1 or 2\r\n");
        return;
    }
    SharedSnapshot_t snapshot;
    if (ThermalCmd_ReadSnapshot(&snapshot)) {
        ThermalCmd_PrintTecTemperature(&snapshot.thermal, index);
    }
}

void Cmd_GetTecCurrent(unsigned argc, char *const argv[])
{
    uint8_t index;
    if (argc != 1U || !ThermalCmd_ParseTecNumber(argv[0], &index)) {
        debug_printf("[CMD] TEC number must be 1 or 2\r\n");
        return;
    }
    SharedSnapshot_t snapshot;
    if (ThermalCmd_ReadSnapshot(&snapshot)) {
        ThermalCmd_PrintTecCurrent(&snapshot.thermal, index);
    }
}

void Cmd_GetModuleTemperature(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    SharedSnapshot_t snapshot;
    if (ThermalCmd_ReadSnapshot(&snapshot)) {
        ThermalCmd_PrintModuleTemperature(&snapshot.thermal);
    }
}

void Cmd_GetDdmStatus(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    SharedSnapshot_t snapshot;
    if (!ThermalCmd_ReadSnapshot(&snapshot)) { return; }
    debug_printf("[CMD] DDM: alarm=0x%08" PRIX32 " warning=0x%08" PRIX32 "\r\n",
                 snapshot.alarm.alarm_bits, snapshot.alarm.warning_bits);
}

static bool ThermalCmd_ParseSignedValue(const char *text, int32_t *value)
{
    bool negative = false;
    uint32_t parsed = 0U;
    if (*text == '-') { negative = true; ++text; }
    if (*text == '\0') { return false; }
    for (; *text != '\0'; ++text) {
        if (*text < '0' || *text > '9') { return false; }
        const uint32_t digit = (uint32_t)(*text - '0');
        if (parsed > (uint32_t)INT32_MAX / 10U ||
            (parsed == (uint32_t)INT32_MAX / 10U &&
             digit > (uint32_t)INT32_MAX % 10U)) {
            return false;
        }
        parsed = parsed * 10U + digit;
    }
    *value = negative ? -(int32_t)parsed : (int32_t)parsed;
    return true;
}

static bool ThermalCmd_ParseTecNumber(const char *text, uint8_t *index)
{
    if (text[0] < '1' || text[0] > ('0' + THERMAL_TEC_COUNT) || text[1] != '\0') {
        return false;
    }
    *index = (uint8_t)(text[0] - '1');
    return true;
}

typedef struct {
    AppOpcode_t opcode;
    uint8_t tec_index;
    int32_t value;
} ThermalCmdSetting_t;

static bool ThermalCmd_SendSetting(AppTaskId_t source, uint32_t id, const void *context)
{
    const ThermalCmdSetting_t *setting = context;
    switch (setting->opcode) {
    case APP_CMD_TEC_TEMPERATURE:
        return ThermalTask_SetTecTemperature(setting->tec_index, setting->value, source, id);
    case APP_CMD_TEC_CURRENT:
        return ThermalTask_SetTecCurrent(setting->tec_index, setting->value, source, id);
    case APP_CMD_MODULE_TEMPERATURE:
        return ThermalTask_SetModuleTemperature(setting->value, source, id);
    default:
        return false;
    }
}

static void ThermalCmd_Submit(AppOpcode_t opcode, uint8_t tec_index, const char *field,
                              const char *text)
{
    int32_t value;
    if (!ThermalCmd_ParseSignedValue(text, &value)) {
        debug_printf("[CMD] invalid %s: use signed decimal\r\n", field);
        return;
    }
    const ThermalCmdSetting_t setting = {
        .opcode = opcode, .tec_index = tec_index, .value = value
    };
    (void)CmdRequest_Send(opcode, ThermalCmd_SendSetting, &setting);
}

void Cmd_SetTecTemperature(unsigned argc, char *const argv[])
{
    uint8_t index;
    if (argc != 2U || !ThermalCmd_ParseTecNumber(argv[0], &index)) {
        debug_printf("[CMD] TEC number must be 1 or 2\r\n");
        return;
    }
    ThermalCmd_Submit(APP_CMD_TEC_TEMPERATURE, index, "TEC temperature", argv[1]);
}

void Cmd_SetTecCurrent(unsigned argc, char *const argv[])
{
    uint8_t index;
    if (argc != 2U || !ThermalCmd_ParseTecNumber(argv[0], &index)) {
        debug_printf("[CMD] TEC number must be 1 or 2\r\n");
        return;
    }
    ThermalCmd_Submit(APP_CMD_TEC_CURRENT, index, "TEC current", argv[1]);
}

void Cmd_SetModuleTemperature(unsigned argc, char *const argv[])
{
    if (argc != 1U) { return; }
    ThermalCmd_Submit(APP_CMD_MODULE_TEMPERATURE, 0U, "module temperature", argv[0]);
}
