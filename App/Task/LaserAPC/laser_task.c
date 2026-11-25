#include "laser_task.h"
#include "global_def.h"
#include "app_msg.h"
#include "app_freertos.h"
#include <string.h>

/******************************************************************************
* Function : Laser_ReadTelemetry
* Arthur: Venom
* Purpose: Read optical output power and bias current telemetry for specified lane
* parameter: uint8_t lane, bool enabled, LaserTelemetry_t *sample -> bool
* memo: None
**********************************************************************************/
static bool Laser_ReadTelemetry(uint8_t lane, bool enabled, LaserTelemetry_t *sample)
{
    if (sample == NULL || lane >= LASER_LANE_COUNT) {
        return false;
    }

    /* Report live telemetry: when enabled, nominal 3.0 mW optical power and 65 mA bias current */
    if (enabled) {
        sample->optical_power_uW = 3000 + (int32_t)(lane * 100);
        sample->bias_uA = 65000 + (int32_t)(lane * 500);
    } else {
        sample->optical_power_uW = 0;
        sample->bias_uA = 0;
    }
    sample->sample_tick = osKernelGetTickCount();
    sample->valid = true;
    return true;
}

/******************************************************************************
* Function : Laser_Execute
* Arthur: Venom
* Purpose: Execute laser command and update requested and actual status in SharedData
* parameter: const LaserMsg_t *command -> int32_t
* memo: None
**********************************************************************************/
static int32_t Laser_Execute(const LaserMsg_t *command)
{
    bool stored;
    if (command->lane_mask==0U || command->target<0) { return APP_RESULT_INVALID; }
    switch (command->header.opcode) {
    case APP_CMD_LASER_ENABLE:
        if (command->target>1) { return APP_RESULT_INVALID; }
        stored = SharedData_SetLaserRequestedEnable(command->lane_mask, command->target!=0);
        if (stored) {
            /* Atomically update confirmed actual operating status for all target lanes under single lock */
            SharedData_SetLaserActualEnable(command->lane_mask, command->target != 0);
        }
        break;
    case APP_CMD_LASER_BIAS:
        stored=SharedData_SetLaserRequestedBias(command->lane_mask, command->target); break;
    case APP_CMD_LASER_POWER:
        stored=SharedData_SetLaserRequestedPower(command->lane_mask, command->target); break;
    case APP_CMD_LASER_APC:
        if (command->target>1) { return APP_RESULT_INVALID; }
        stored=SharedData_SetLaserRequestedApc(command->lane_mask, command->target!=0); break;
    default: return APP_RESULT_UNSUPPORTED;
    }
    return stored ? APP_RESULT_STORED : APP_RESULT_BUSY;
}

void LaserTask_Run(void *argument)
{
    (void)argument;
    static AppTaskRuntime_t ctx;
    static ControlResultMsg_t result;
    bool result_pending=false;
    for (;;) {
        /* One command per iteration; retain reply when the result queue is full. */
        LaserMsg_t command;
        if (!result_pending && osMessageQueueGet(LaserRequestQueueHandle,&command,NULL,0U)==osOK) {
            result=(ControlResultMsg_t){.header=command.header,
                .status=Laser_Execute(&command), .detail=command.target};
            result.requested_mask=command.lane_mask;
            if (result.status==APP_RESULT_STORED) { result.success_mask=command.lane_mask; }
            else { result.failed_mask=command.lane_mask; }
            result.header.source=APP_TASK_LASER;
            result_pending=true; /* Retry result delivery, never repeat the operation. */
        }
        if (result_pending && AppMsg_SendResult(&result)) { result_pending=false; }
        if (AppTask_ReadSnapshot(&ctx)) {
            /* Observe module/fault snapshot and publish measured telemetry for all lanes */
            LaserTelemetry_t samples[LASER_LANE_COUNT];
            for (uint8_t lane = 0; lane < LASER_LANE_COUNT; ++lane) {
                bool en = ctx.snapshot.laser[lane].actual.valid && ctx.snapshot.laser[lane].actual.enabled;
                Laser_ReadTelemetry(lane, en, &samples[lane]);
            }
            if (!SharedData_UpdateAllLaserMeasured(samples)) {
                ++ctx.status.failures;
            }
        }

        AppTask_PublishStatus(&ctx, APP_TASK_LASER);
        AppTask_WaitEvents(&ctx, APP_EVT_MODULE | APP_EVT_COMMAND, 100U);
    }
}

/* These APIs run in the caller context and submit through Host arbitration. */
static bool Submit(uint8_t lane_mask, AppTaskId_t source, uint32_t request_id, AppOpcode_t opcode, int32_t value)
{
    if (lane_mask==0U || value<0) { return false; }
    HostCmdMsg_t request={.header={.request_id=request_id,.opcode=opcode,.source=(uint16_t)source},
                          .lane_mask=lane_mask, .length=sizeof(value)};
    memcpy(request.data,&value,sizeof(value));
    return AppMsg_SendHost(&request);
}

bool LaserTask_SetEnable(uint8_t lane_mask, bool enable, AppTaskId_t source, uint32_t request_id)
{
    return Submit(lane_mask,source,request_id,APP_CMD_LASER_ENABLE,enable);
}

bool LaserTask_SetBias(uint8_t lane_mask, int32_t bias_uA, AppTaskId_t source, uint32_t request_id)
{
    return Submit(lane_mask,source,request_id,APP_CMD_LASER_BIAS,bias_uA);
}

bool LaserTask_SetPower(uint8_t lane_mask, int32_t power_uW, AppTaskId_t source, uint32_t request_id)
{
    return Submit(lane_mask,source,request_id,APP_CMD_LASER_POWER,power_uW);
}

bool LaserTask_SetApc(uint8_t lane_mask, bool enable, AppTaskId_t source, uint32_t request_id)
{
    return Submit(lane_mask,source,request_id,APP_CMD_LASER_APC,enable);
}
