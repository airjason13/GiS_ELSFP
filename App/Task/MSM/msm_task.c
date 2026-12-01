#include "msm_task.h"
#include "global_def.h"
#include "msm_core.h"
#include "msm_ops.h"
#include "msm_test.h"
#include "app_msg.h"
#include "app_freertos.h"
#include <string.h>

bool MsmTask_SetState(MsmState_t state, AppTaskId_t source, uint32_t id)
{
    if ((unsigned)state>=MSM_STATE_COUNT) { return false; }
    const uint32_t value=(uint32_t)state;
    HostCmdMsg_t request={.header={.request_id=id,.opcode=APP_CMD_MSM_SET_STATE,.source=source},
                          .length=sizeof(value)};
    memcpy(request.data,&value,sizeof(value));
    return AppMsg_SendHost(&request);
}

bool MsmTask_SetSignal(AppOpcode_t opcode, uint32_t value, AppTaskId_t source, uint32_t id)
{
    if (value>1U || opcode<APP_CMD_MSM_RESET || opcode>APP_CMD_MSM_DONE ||
        (opcode==APP_CMD_MSM_DONE && value!=1U)) { return false; }
    HostCmdMsg_t request={.header={.request_id=id,.opcode=opcode,.source=source},
                          .length=sizeof(value)};
    memcpy(request.data,&value,sizeof(value));
    return AppMsg_SendHost(&request);
}


/* Set to 0 to disable MSM diagnostics without changing state-machine logic. */
#ifndef MSM_DEBUG_ENABLE
#define MSM_DEBUG_ENABLE 1
#endif

typedef struct {
    MsmCore_t machine;
    AppTaskRuntime_t runtime;
    ControlResultMsg_t result;
    uint32_t state_sequence;
    uint32_t notify_pending;
    bool publish_pending;
    bool command_pending;
    bool result_ready;
    bool state_selected;
#if MSM_DEBUG_ENABLE
    uint32_t last_status_tick;
    uint32_t status_interval;
#endif
} MsmTaskContext_t;

/* ==================== Initialization ==================== */
static void Msm_Init(MsmTaskContext_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->publish_pending = true;
    const MsmOps_t ops = {
        .enter = MsmOps_Enter,
        .exit = MsmOps_Exit
    };
    MsmCore_Init(&ctx->machine, &ops, NULL);
	
#if MSM_DEBUG_ENABLE
/*
    ctx->last_status_tick = osKernelGetTickCount();
    ctx->status_interval = osKernelGetTickFreq() * 5U;
    const uint32_t period = osKernelGetTickFreq() / 100U +
                           ((osKernelGetTickFreq() % 100U) != 0U);
    debug_printf("[MSM] start state=%s poll=%" PRIu32 " ticks\r\n",
                 MsmCore_StateName(ctx->machine.state), period);
    debug_printf("[MSM] hardware hooks pending; waiting for real completion\r\n");
*/
    debug_printf("[MSM] start state=%s \r\n",
                 MsmCore_StateName(ctx->machine.state));
    debug_printf("[MSM] hardware hooks pending; waiting for real completion\r\n");

#endif
}

/* ==================== Command Queue ==================== */
static int32_t Msm_ExecuteCommand(MsmTaskContext_t *ctx, const MsmMsg_t *command)
{
    switch (command->header.opcode) {
    case APP_CMD_MSM_PUBLISH:
        return APP_RESULT_OK;
    case APP_CMD_MSM_SET_STATE:
        return MsmTest_SetState(&ctx->machine, command->value);
    default:
        return MsmTest_SetSignal(&ctx->machine, command->header.opcode, command->value);
    }
}

static void Msm_ProcessCommand(MsmTaskContext_t *ctx)
{
    ctx->state_selected = false;
    if (ctx->command_pending || ctx->notify_pending != 0U) { return; }
    MsmMsg_t command;
    if (osMessageQueueGet(MsmMsgQueueHandle, &command, NULL, 0U) != osOK) { return; }

    ctx->command_pending = true;
    ctx->result = (ControlResultMsg_t){
        .header = command.header,
        .status = Msm_ExecuteCommand(ctx, &command)
    };
    ctx->result.header.source = APP_TASK_MSM;
    ctx->state_selected = command.header.opcode == APP_CMD_MSM_SET_STATE &&
                          ctx->result.status == APP_RESULT_OK;
    if (ctx->result.status == APP_RESULT_OK) { ctx->publish_pending = true; }
    else { ctx->result_ready = true; }
}

/* ==================== State Processing ==================== */
static void Msm_UpdateState(MsmTaskContext_t *ctx)
{
    MsmSignals_t signals_in;
    MsmOps_ReadSignals(&ctx->machine, &signals_in);
    MsmTest_ApplySignals(&signals_in);
    if (AppTask_ReadSnapshot(&ctx->runtime) && ctx->runtime.snapshot.fault.valid) {
        signals_in.fault |= ctx->runtime.snapshot.fault.latched_bits != 0U;
    }
#if MSM_DEBUG_ENABLE
    const MsmState_t previous_state = ctx->machine.state;
#endif
    /* A direct selection skips normal stepping for this iteration only. */
    const bool changed = !ctx->state_selected && MsmCore_Step(&ctx->machine, &signals_in);
    ctx->publish_pending |= changed;
#if MSM_DEBUG_ENABLE
    if (changed) {
        debug_printf("[MSM] %s -> %s\r\n",
                     MsmCore_StateName(previous_state),
                     MsmCore_StateName(ctx->machine.state));
    }
	/*
    const uint32_t now = osKernelGetTickCount();
    if ((uint32_t)(now - ctx->last_status_tick) >= ctx->status_interval) {
        ctx->last_status_tick = now;
        debug_printf("[MSM] state=%s\r\n",
                     MsmCore_StateName(ctx->machine.state));
    }
    */
#endif
}

/* ==================== State Publication ==================== */
static void Msm_PublishState(MsmTaskContext_t *ctx)
{
    if (!ctx->publish_pending) { return; }
    const ModuleStatus_t module = {
        .state = (uint32_t)ctx->machine.state,
        .power = SHARED_POWER_UNKNOWN,
        .sample_tick = osKernelGetTickCount(),
        .valid = true,
        .broadcast_sequence = ctx->state_sequence + 1U
    };
    if (!SharedData_UpdateModule(&module)) {
        ++ctx->runtime.status.failures;
        return;
    }
    ctx->state_sequence = module.broadcast_sequence;
    ctx->publish_pending = false;
    if (ctx->command_pending && !ctx->result_ready) {
        ctx->result.detail = (int32_t)ctx->state_sequence;
        ctx->result_ready = true;
    }
    ctx->notify_pending |= APP_OTHER_TASKS(APP_TASK_MSM) & ~APP_TASK_BIT(APP_TASK_CMD);
}

static void Msm_NotifyTasks(MsmTaskContext_t *ctx)
{
    if (ctx->notify_pending == 0U) { return; }
    ctx->notify_pending = AppEvents_NotifyTargets(ctx->notify_pending, APP_EVT_MSM_STATE);
    if (ctx->notify_pending != 0U) { ++ctx->runtime.status.failures; }
}

/* ==================== Result Delivery ==================== */
static void Msm_ReplyResult(MsmTaskContext_t *ctx)
{
    if (!ctx->command_pending || !ctx->result_ready || ctx->notify_pending != 0U) { return; }
    if (AppMsg_SendResult(&ctx->result)) {
        ctx->command_pending = false;
        ctx->result_ready = false;
    }
}

/* ==================== Task Entry ==================== */
void MsmTask_Run(void *argument)
{
    (void)argument;
    static MsmTaskContext_t ctx;
    Msm_Init(&ctx);
    for (;;) {
        Msm_ProcessCommand(&ctx);
        Msm_UpdateState(&ctx);
        Msm_PublishState(&ctx);
        Msm_NotifyTasks(&ctx);
        Msm_ReplyResult(&ctx);

        AppTask_PublishStatus(&ctx.runtime, APP_TASK_MSM);
        AppTask_WaitEvents(&ctx.runtime, MSM_EVT_ALL, 10U);
    }
}
