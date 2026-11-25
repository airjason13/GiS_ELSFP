/**
  ******************************************************************************
  * @file    mock_laser_task.c
  * @brief   Mock Laser Physical Simulation Task with Dynamic Optical Response
  *          Provides link-time zero-intrusion replacement for production laser_task.c
  ******************************************************************************
  */
#include "laser_task.h"
#include "mock_sim.h"
#include "global_def.h"
#include "app_msg.h"
#include "app_freertos.h"
#include <string.h>

/* Per-channel dynamic state in microamps and microwatts */
static int32_t s_sim_bias_uA[LASER_LANE_COUNT] = {0};
static int32_t s_sim_power_uW[LASER_LANE_COUNT] = {0};

/******************************************************************************
* Function : MockLaser_Execute
* Arthur: Venom
* Purpose: Process and execute laser control commands in mock environment
* parameter: const LaserMsg_t *command -> int32_t (execution status code)
* memo: None
**********************************************************************************/
static int32_t MockLaser_Execute(const LaserMsg_t *command)
{
    bool stored = false;
    if (command->lane_mask == 0U || command->target < 0) {
        return APP_RESULT_INVALID;
    }

    switch (command->header.opcode) {
    case APP_CMD_LASER_ENABLE:
        if (command->target > 1) {
            return APP_RESULT_INVALID;
        }
        stored = SharedData_SetLaserRequestedEnable(command->lane_mask, command->target != 0);
        if (stored) {
            /* Atomically update confirmed operating status for all target lanes */
            SharedData_SetLaserActualEnable(command->lane_mask, command->target != 0);
        }
        break;

    case APP_CMD_LASER_BIAS:
        stored = SharedData_SetLaserRequestedBias(command->lane_mask, command->target);
        break;

    case APP_CMD_LASER_POWER:
        stored = SharedData_SetLaserRequestedPower(command->lane_mask, command->target);
        break;

    case APP_CMD_LASER_APC:
        if (command->target > 1) {
            return APP_RESULT_INVALID;
        }
        stored = SharedData_SetLaserRequestedApc(command->lane_mask, command->target != 0);
        break;

    default:
        return APP_RESULT_UNSUPPORTED;
    }

    return stored ? APP_RESULT_STORED : APP_RESULT_BUSY;
}

/******************************************************************************
* Function : MockLaser_UpdatePhysics
* Arthur: Venom
* Purpose: Calculate dynamic L-I curve, rise/fall inertia and sensor noise (integer math)
* parameter: const SharedSnapshot_t *snapshot, LaserTelemetry_t *samples, uint8_t *active_count -> void
* memo: First-order low pass filter simulates optical rise time (~80-100ms)
**********************************************************************************/
static void MockLaser_UpdatePhysics(const SharedSnapshot_t *snapshot,
                                    LaserTelemetry_t *samples,
                                    uint8_t *active_count)
{
    uint32_t now = osKernelGetTickCount();
    uint8_t active = 0U;
    bool fault_active = (MockSim_GetFaultMask() & MOCK_FAULT_LASER) != 0U;

    for (uint8_t ch = 0; ch < LASER_LANE_COUNT; ++ch) {
        bool en = snapshot->laser[ch].actual.valid && snapshot->laser[ch].actual.enabled && !fault_active;

        /* Target bias current: default 65mA + channel offset or user-configured */
        int32_t target_bias = 0;
        if (en) {
            if (snapshot->laser[ch].requested.bias_valid && snapshot->laser[ch].requested.bias_uA > 0) {
                target_bias = snapshot->laser[ch].requested.bias_uA;
            } else {
                target_bias = 65000 + (int32_t)(ch * 500);
            }
        }

        /* 1st-order inertia rise/fall response */
        int32_t delta = (target_bias - s_sim_bias_uA[ch]) / 3;
        s_sim_bias_uA[ch] += delta;
        if (!en && s_sim_bias_uA[ch] < 100) {
            s_sim_bias_uA[ch] = 0;
        }

        /* L-I Curve physics: Threshold current & slope efficiency */
        int32_t ith = 14500 + (int32_t)(ch * 120);
        int32_t slope_per_10k = 590 + (int32_t)(ch * 3); /* 0.059 .. 0.061 */

        if (s_sim_bias_uA[ch] <= ith) {
            /* Sub-threshold spontaneous emission */
            if (s_sim_bias_uA[ch] > 1000) {
                s_sim_power_uW[ch] = (s_sim_bias_uA[ch] * 15) / ith;
            } else {
                s_sim_power_uW[ch] = 0;
            }
        } else {
            /* Lasing region above threshold: P = eta * (I - Ith) + P_spont */
            s_sim_power_uW[ch] = 15 + ((s_sim_bias_uA[ch] - ith) * slope_per_10k) / 10000;
        }

        /* Sensor ADC measurement dither */
        int32_t dither_bias = 0;
        int32_t dither_pwr = 0;
        if (en && s_sim_bias_uA[ch] > ith) {
            active++;
            dither_bias = (int32_t)((now + ch * 7U) % 21U) - 10;
            dither_pwr = (int32_t)((now / 2U + ch * 13U) % 7U) - 3;
        }

        int32_t final_bias = s_sim_bias_uA[ch] + dither_bias;
        int32_t final_pwr = s_sim_power_uW[ch] + dither_pwr;
        if (final_bias < 0) final_bias = 0;
        if (final_pwr < 0) final_pwr = 0;

        samples[ch].bias_uA = final_bias;
        samples[ch].optical_power_uW = final_pwr;
        samples[ch].sample_tick = now;
        samples[ch].valid = true;
    }

    *active_count = active;
}

/******************************************************************************
* Function : LaserTask_Run
* Arthur: Venom
* Purpose: Main execution thread for Mock Laser Simulation Task
* parameter: void *argument -> void
* memo: Link-time replacement for production LaserTask_Run
**********************************************************************************/
void LaserTask_Run(void *argument)
{
    (void)argument;
    static AppTaskRuntime_t ctx;
    static ControlResultMsg_t result;
    bool result_pending = false;

    MockSim_Init();

    for (;;) {
        /* 1. Process queued host commands */
        LaserMsg_t command;
        if (!result_pending && osMessageQueueGet(LaserRequestQueueHandle, &command, NULL, 0U) == osOK) {
            result = (ControlResultMsg_t){
                .header = command.header,
                .status = MockLaser_Execute(&command),
                .detail = command.target
            };
            result.requested_mask = command.lane_mask;
            if (result.status == APP_RESULT_STORED) {
                result.success_mask = command.lane_mask;
            } else {
                result.failed_mask = command.lane_mask;
            }
            result.header.source = APP_TASK_LASER;
            result_pending = true;
        }

        /* 2. Deliver result reply */
        if (result_pending && AppMsg_SendResult(&result)) {
            result_pending = false;
        }

        /* 3. Run physical simulation and publish telemetry */
        if (AppTask_ReadSnapshot(&ctx)) {
            LaserTelemetry_t samples[LASER_LANE_COUNT];
            uint8_t active_lasers = 0U;

            MockLaser_UpdatePhysics(&ctx.snapshot, samples, &active_lasers);

            /* Publish to SharedData */
            if (!SharedData_UpdateAllLaserMeasured(samples)) {
                ++ctx.status.failures;
            }

            /* Coupling: inform thermal simulation of active emitting count */
            MockSim_SetActiveLaserCount(active_lasers);
        }

        AppTask_PublishStatus(&ctx, APP_TASK_LASER);

        /* 20ms physics update period */
        AppTask_WaitEvents(&ctx, APP_EVT_MODULE | APP_EVT_COMMAND, 20U);
    }
}

/******************************************************************************
* Function : LaserSubmit_Helper
* Arthur: Venom
* Purpose: Helper to submit laser control requests through Host queue
* parameter: uint8_t lane_mask, AppTaskId_t source, uint32_t request_id, AppOpcode_t opcode, int32_t value -> bool
* memo: Runs in caller context
**********************************************************************************/
static bool LaserSubmit_Helper(uint8_t lane_mask, AppTaskId_t source, uint32_t request_id, AppOpcode_t opcode, int32_t value)
{
    if (lane_mask == 0U || value < 0) {
        return false;
    }
    HostCmdMsg_t request = {
        .header = {
            .request_id = request_id,
            .opcode = opcode,
            .source = (uint16_t)source
        },
        .lane_mask = lane_mask,
        .length = sizeof(value)
    };
    memcpy(request.data, &value, sizeof(value));
    return AppMsg_SendHost(&request);
}

/******************************************************************************
* Function : LaserTask_SetEnable
* Arthur: Venom
* Purpose: Request laser enable/disable via Host arbitration
* parameter: uint8_t lane_mask, bool enable, AppTaskId_t source, uint32_t request_id -> bool
* memo: Public API
**********************************************************************************/
bool LaserTask_SetEnable(uint8_t lane_mask, bool enable, AppTaskId_t source, uint32_t request_id)
{
    return LaserSubmit_Helper(lane_mask, source, request_id, APP_CMD_LASER_ENABLE, enable);
}

/******************************************************************************
* Function : LaserTask_SetBias
* Arthur: Venom
* Purpose: Request laser bias current setting via Host arbitration
* parameter: uint8_t lane_mask, int32_t bias_uA, AppTaskId_t source, uint32_t request_id -> bool
* memo: Public API
**********************************************************************************/
bool LaserTask_SetBias(uint8_t lane_mask, int32_t bias_uA, AppTaskId_t source, uint32_t request_id)
{
    return LaserSubmit_Helper(lane_mask, source, request_id, APP_CMD_LASER_BIAS, bias_uA);
}

/******************************************************************************
* Function : LaserTask_SetPower
* Arthur: Venom
* Purpose: Request laser optical target power setting via Host arbitration
* parameter: uint8_t lane_mask, int32_t power_uW, AppTaskId_t source, uint32_t request_id -> bool
* memo: Public API
**********************************************************************************/
bool LaserTask_SetPower(uint8_t lane_mask, int32_t power_uW, AppTaskId_t source, uint32_t request_id)
{
    return LaserSubmit_Helper(lane_mask, source, request_id, APP_CMD_LASER_POWER, power_uW);
}

/******************************************************************************
* Function : LaserTask_SetApc
* Arthur: Venom
* Purpose: Request laser APC mode enable/disable via Host arbitration
* parameter: uint8_t lane_mask, bool enable, AppTaskId_t source, uint32_t request_id -> bool
* memo: Public API
**********************************************************************************/
bool LaserTask_SetApc(uint8_t lane_mask, bool enable, AppTaskId_t source, uint32_t request_id)
{
    return LaserSubmit_Helper(lane_mask, source, request_id, APP_CMD_LASER_APC, enable);
}
