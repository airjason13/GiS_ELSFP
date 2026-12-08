#include "safety_task.h"
#include "global_def.h"

typedef struct {
    AppTaskRuntime_t runtime;
    uint32_t pending_fault_bits;
    uint32_t notify_targets;
} SafetyTaskContext_t;

/* Safety policy: warnings remain reportable only; alarm bits become
 * candidate fault bits. Replace this mapping when the final fault map exists. */
static uint32_t Safety_GetCriticalFaults(const SharedSnapshot_t *snapshot)
{
    return snapshot->alarm.alarm_bits;
}

static void Safety_DetectFaults(SafetyTaskContext_t *ctx)
{
    if (!AppTask_ReadSnapshot(&ctx->runtime)) { return; }

    const uint32_t candidates = Safety_GetCriticalFaults(&ctx->runtime.snapshot);
    ctx->pending_fault_bits |= candidates & ~ctx->runtime.snapshot.fault.latched_bits;
}

static void Safety_PublishFaults(SafetyTaskContext_t *ctx)
{
    if (ctx->pending_fault_bits == 0U) { return; }

    /* TODO: apply required hardware protection before latching the fault. */
    if (!SharedData_LatchFault(ctx->pending_fault_bits)) {
        ++ctx->runtime.status.failures;
        return;
    }

    ctx->pending_fault_bits = 0U;
    /* Safety owns fault publication and immediately wakes MSM. */
    ctx->notify_targets |= APP_TASK_BIT(APP_TASK_MSM);
}

static void Safety_NotifyFault(SafetyTaskContext_t *ctx)
{
    if (ctx->notify_targets == 0U) { return; }

    ctx->notify_targets = AppEvents_NotifyTargets(ctx->notify_targets, MSM_EVT_FAULT);
    if (ctx->notify_targets != 0U) { ++ctx->runtime.status.failures; }
}

void SafetyTask_Run(void *argument)
{
    (void)argument;
    static SafetyTaskContext_t ctx;
    for (;;) {
        Safety_DetectFaults(&ctx);
        Safety_PublishFaults(&ctx);
        Safety_NotifyFault(&ctx);

        AppTask_PublishStatus(&ctx.runtime, APP_TASK_SAFETY);
        AppTask_WaitEvents(&ctx.runtime, APP_EVT_MSM_STATE | SAFETY_EVT_ALARM, 10U);
    }
}
