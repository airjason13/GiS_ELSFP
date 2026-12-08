#include "thermal_task.h"
#include "global_def.h"
#include "app_msg.h"
#include "app_freertos.h"
#include <string.h>

/* Called by this Task only. Return true when a complete hardware sample is
 * available. Each measurement must set its own available-mask bit. */
static bool Thermal_ReadTelemetry(ThermalTelemetry_t *sample)
{
    (void)sample;
    /* TODO: read both TEC controllers and the module temperature sensor. */
    return false;
}

/* Development telemetry enters through the owning ThermalTEC Task, matching
 * the future path used by actual sensors. */
static int32_t Thermal_ApplyTelemetry(const TecMsg_t *command)
{
    static ThermalTelemetry_t sample;

    switch (command->header.opcode) {
    case APP_CMD_TEC_TEMPERATURE:
        if (command->tec_index >= THERMAL_TEC_COUNT) { return APP_RESULT_INVALID; }
        sample.tec_temperature_mdegC[command->tec_index] = command->target;
        sample.available_mask |= THERMAL_AVAILABLE_TEC_TEMPERATURE(command->tec_index);
        break;
    case APP_CMD_TEC_CURRENT:
        if (command->tec_index >= THERMAL_TEC_COUNT) { return APP_RESULT_INVALID; }
        sample.tec_current_mA[command->tec_index] = command->target;
        sample.available_mask |= THERMAL_AVAILABLE_TEC_CURRENT(command->tec_index);
        break;
    case APP_CMD_MODULE_TEMPERATURE:
        sample.module_temperature_mdegC = command->target;
        sample.available_mask |= THERMAL_AVAILABLE_MODULE_TEMPERATURE;
        break;
    default:
        return APP_RESULT_UNSUPPORTED;
    }

    return SharedData_UpdateThermal(&sample) ? APP_RESULT_STORED : APP_RESULT_BUSY;
}

static bool Thermal_Submit(AppOpcode_t opcode, uint8_t tec_index, int32_t value,
                           AppTaskId_t source, uint32_t request_id)
{
    HostCmdMsg_t request = {
        .header = {.request_id = request_id, .opcode = opcode, .source = (uint16_t)source},
        .target_index = tec_index,
        .length = sizeof(value)
    };
    memcpy(request.data, &value, sizeof(value));
    return AppMsg_SendHost(&request);
}

bool ThermalTask_SetTecTemperature(uint8_t tec_index, int32_t temperature_mdegC,
                                   AppTaskId_t source, uint32_t request_id)
{
    return Thermal_Submit(APP_CMD_TEC_TEMPERATURE, tec_index, temperature_mdegC,
                          source, request_id);
}

bool ThermalTask_SetTecCurrent(uint8_t tec_index, int32_t current_mA,
                               AppTaskId_t source, uint32_t request_id)
{
    return Thermal_Submit(APP_CMD_TEC_CURRENT, tec_index, current_mA, source, request_id);
}

bool ThermalTask_SetModuleTemperature(int32_t temperature_mdegC,
                                      AppTaskId_t source, uint32_t request_id)
{
    return Thermal_Submit(APP_CMD_MODULE_TEMPERATURE, 0U, temperature_mdegC,
                          source, request_id);
}

void ThermalTask_Run(void *argument)
{
    (void)argument;
    static AppTaskRuntime_t ctx;
    static ControlResultMsg_t result;
    bool result_pending = false;

    for (;;) {
        TecMsg_t command;
        if (!result_pending &&
            osMessageQueueGet(TecMsgQueueHandle, &command, NULL, 0U) == osOK) {
            result = (ControlResultMsg_t){
                .header = command.header,
                .status = Thermal_ApplyTelemetry(&command),
                .detail = command.target
            };
            result.header.source = APP_TASK_TEC;
            result_pending = true;
        }
        if (result_pending && AppMsg_SendResult(&result)) { result_pending = false; }

        if (AppTask_ReadSnapshot(&ctx)) {
            ThermalTelemetry_t sample = {0};
            if (Thermal_ReadTelemetry(&sample) && !SharedData_UpdateThermal(&sample)) {
                ++ctx.status.failures;
            }
        }
        AppTask_PublishStatus(&ctx, APP_TASK_TEC);
        AppTask_WaitEvents(&ctx, APP_EVT_MSM_STATE | APP_EVT_COMMAND, 100U);
    }
}
