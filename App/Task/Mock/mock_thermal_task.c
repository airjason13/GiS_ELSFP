/**
  ******************************************************************************
  * @file    mock_thermal_task.c
  * @brief   Mock Thermal TEC Simulation Task with Thermodynamic Balance Model
  *          Provides link-time zero-intrusion replacement for production thermal_task.c
  *          Aligned with dual-TEC + module ThermalTelemetry_t SharedData API.
  ******************************************************************************
  */
#include "thermal_task.h"
#include "mock_sim.h"
#include "global_def.h"
#include "app_msg.h"
#include "app_freertos.h"
#include <stdio.h>
#include <string.h>

/* Thermodynamic state in millidegrees Celsius and milliamperes */
static int32_t s_current_temp_mdegC = 32000; /* Power-on starts at ambient 32.0 C */
static int32_t s_tec_current_mA = 350;

/* Optional per-channel overrides submitted via ThermalTask_Set* commands */
static ThermalTelemetry_t s_override_sample;

/******************************************************************************
* Function : MockThermal_Submit
* Arthur: Venom
* Purpose: Submit thermal command message through Host arbitration queue
* parameter: AppOpcode_t opcode, uint8_t tec_index, int32_t value, AppTaskId_t source, uint32_t request_id -> bool
* memo: Mirrors production thermal_task.c submission path
**********************************************************************************/
static bool MockThermal_Submit(AppOpcode_t opcode, uint8_t tec_index, int32_t value,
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

/******************************************************************************
* Function : MockThermal_ApplyCommand
* Arthur: Venom
* Purpose: Apply thermal telemetry command from TecMsgQueue to mock override state
* parameter: const TecMsg_t *command -> int32_t (AppResultStatus_t)
* memo: Keeps CLI set tec/module commands functional in Mock build mode
**********************************************************************************/
static int32_t MockThermal_ApplyCommand(const TecMsg_t *command)
{
    switch (command->header.opcode) {
    case APP_CMD_TEC_TEMPERATURE:
        if (command->tec_index >= THERMAL_TEC_COUNT) { return APP_RESULT_INVALID; }
        s_override_sample.tec_temperature_mdegC[command->tec_index] = command->target;
        s_override_sample.available_mask |= (uint8_t)THERMAL_AVAILABLE_TEC_TEMPERATURE(command->tec_index);
        break;
    case APP_CMD_TEC_CURRENT:
        if (command->tec_index >= THERMAL_TEC_COUNT) { return APP_RESULT_INVALID; }
        s_override_sample.tec_current_mA[command->tec_index] = command->target;
        s_override_sample.available_mask |= (uint8_t)THERMAL_AVAILABLE_TEC_CURRENT(command->tec_index);
        break;
    case APP_CMD_MODULE_TEMPERATURE:
        s_override_sample.module_temperature_mdegC = command->target;
        s_override_sample.available_mask |= (uint8_t)THERMAL_AVAILABLE_MODULE_TEMPERATURE;
        break;
    default:
        return APP_RESULT_UNSUPPORTED;
    }

    return APP_RESULT_STORED;
}

/******************************************************************************
* Function : MockThermal_UpdatePhysics
* Arthur: Venom
* Purpose: Calculate thermodynamic heat balance, Peltier cooling and thermal coupling (integer math)
* parameter: ThermalTelemetry_t *sample -> void
* memo: Populates all dual-TEC and module fields; supports forced temperature injection
**********************************************************************************/
static void MockThermal_UpdatePhysics(ThermalTelemetry_t *sample)
{
    uint32_t now = osKernelGetTickCount();
    int32_t forced_mdegC = MockSim_GetForcedTemp();

    if (forced_mdegC > 0) {
        /* Forced temperature injection mode: smooth approach towards forced temperature */
        int32_t temp_diff = forced_mdegC - s_current_temp_mdegC;
        s_current_temp_mdegC += temp_diff / 10;

        /* Simulated TEC controller tries to counter over-temperature */
        s_tec_current_mA = 350 + ((s_current_temp_mdegC - 25000) * 4) / 100;
        if (s_tec_current_mA < 100) s_tec_current_mA = 100;
        if (s_tec_current_mA > 1500) s_tec_current_mA = 1500;
    } else {
        /* Normal closed-loop thermodynamic simulation */
        const int32_t target_sp = 25000;   /* 25.0 C */
        const int32_t ambient_temp = 35000;/* 35.0 C */
        uint8_t active_lasers = MockSim_GetActiveLaserCount();

        /* Thermal load from active laser channels: ~60 mdegC per channel */
        int32_t laser_heat_mdegC = (int32_t)active_lasers * 60;

        /* Closed-loop TEC PID current driving */
        int32_t error = s_current_temp_mdegC - target_sp;
        s_tec_current_mA = 350 + (error * 45) / 1000 + (int32_t)active_lasers * 20;
        if (s_tec_current_mA < 150) s_tec_current_mA = 150;
        if (s_tec_current_mA > 1200) s_tec_current_mA = 1200;

        /* Net Peltier cooling effort vs ambient heat influx */
        int32_t cooling_mdegC = ((s_tec_current_mA - 150) * 16) / 100;
        int32_t heat_in_mdegC = ((ambient_temp - s_current_temp_mdegC) * 12) / 1000 + (laser_heat_mdegC * 15) / 100;

        s_current_temp_mdegC += (heat_in_mdegC - cooling_mdegC);
    }

    /* Small ADC measurement noise */
    int32_t temp_jitter = (int32_t)((now + 3U) % 7U) - 3;
    int32_t curr_jitter = (int32_t)((now + 11U) % 5U) - 2;

    sample->available_mask = 0U;
    for (uint8_t i = 0U; i < THERMAL_TEC_COUNT; ++i) {
        if ((s_override_sample.available_mask & THERMAL_AVAILABLE_TEC_TEMPERATURE(i)) != 0U) {
            sample->tec_temperature_mdegC[i] = s_override_sample.tec_temperature_mdegC[i];
        } else {
            sample->tec_temperature_mdegC[i] = s_current_temp_mdegC + temp_jitter + (int32_t)i * 25;
        }
        if ((s_override_sample.available_mask & THERMAL_AVAILABLE_TEC_CURRENT(i)) != 0U) {
            sample->tec_current_mA[i] = s_override_sample.tec_current_mA[i];
        } else {
            sample->tec_current_mA[i] = s_tec_current_mA + curr_jitter;
        }
        sample->available_mask |= (uint8_t)THERMAL_AVAILABLE_TEC_TEMPERATURE(i);
        sample->available_mask |= (uint8_t)THERMAL_AVAILABLE_TEC_CURRENT(i);
    }

    if ((s_override_sample.available_mask & THERMAL_AVAILABLE_MODULE_TEMPERATURE) != 0U) {
        sample->module_temperature_mdegC = s_override_sample.module_temperature_mdegC;
    } else {
        /* Module case tracks simulated TEC temperature with slight offset */
        sample->module_temperature_mdegC = s_current_temp_mdegC + temp_jitter;
    }
    sample->available_mask |= (uint8_t)THERMAL_AVAILABLE_MODULE_TEMPERATURE;
}

/******************************************************************************
* Function : ThermalTask_SetTecTemperature
* Arthur: Venom
* Purpose: Submit TEC temperature telemetry update via Host arbitration (Mock link-time API)
* parameter: uint8_t tec_index, int32_t temperature_mdegC, AppTaskId_t source, uint32_t request_id -> bool
* memo: None
**********************************************************************************/
bool ThermalTask_SetTecTemperature(uint8_t tec_index, int32_t temperature_mdegC,
                                   AppTaskId_t source, uint32_t request_id)
{
    return MockThermal_Submit(APP_CMD_TEC_TEMPERATURE, tec_index, temperature_mdegC,
                              source, request_id);
}

/******************************************************************************
* Function : ThermalTask_SetTecCurrent
* Arthur: Venom
* Purpose: Submit TEC current telemetry update via Host arbitration (Mock link-time API)
* parameter: uint8_t tec_index, int32_t current_mA, AppTaskId_t source, uint32_t request_id -> bool
* memo: None
**********************************************************************************/
bool ThermalTask_SetTecCurrent(uint8_t tec_index, int32_t current_mA,
                               AppTaskId_t source, uint32_t request_id)
{
    return MockThermal_Submit(APP_CMD_TEC_CURRENT, tec_index, current_mA,
                              source, request_id);
}

/******************************************************************************
* Function : ThermalTask_SetModuleTemperature
* Arthur: Venom
* Purpose: Submit module temperature telemetry update via Host arbitration (Mock link-time API)
* parameter: int32_t temperature_mdegC, AppTaskId_t source, uint32_t request_id -> bool
* memo: None
**********************************************************************************/
bool ThermalTask_SetModuleTemperature(int32_t temperature_mdegC,
                                      AppTaskId_t source, uint32_t request_id)
{
    return MockThermal_Submit(APP_CMD_MODULE_TEMPERATURE, 0U, temperature_mdegC,
                              source, request_id);
}

/******************************************************************************
* Function : ThermalTask_Run
* Arthur: Venom
* Purpose: Main execution thread for Mock Thermal TEC Simulation Task
* parameter: void *argument -> void
* memo: Link-time replacement for production ThermalTask_Run
**********************************************************************************/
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
                .status = MockThermal_ApplyCommand(&command),
                .detail = command.target
            };
            result.header.source = APP_TASK_TEC;
            result_pending = true;
        }
        if (result_pending && AppMsg_SendResult(&result)) {
            result_pending = false;
        }

        if (AppTask_ReadSnapshot(&ctx)) {
            ThermalTelemetry_t sample = {0};
            MockThermal_UpdatePhysics(&sample);

            if (!SharedData_UpdateThermal(&sample)) {
                ++ctx.status.failures;
            }
        }

        AppTask_PublishStatus(&ctx, APP_TASK_TEC);

        /* 50ms periodic sampling */
        AppTask_WaitEvents(&ctx, MSM_EVT_CHANGED | APP_EVT_COMMAND, 50U);
    }
}
