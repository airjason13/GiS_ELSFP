#include "safety_task.h"
#include "global_def.h"

typedef struct {
    AppTaskRuntime_t runtime;
    uint32_t pending_fault_bits;
    uint32_t notify_targets;
    uint32_t recovery_started_tick;
    bool recovery_timer_active;
} SafetyTaskContext_t;

/* Safety policy: warnings remain reportable only; alarm bits become
 * candidate fault bits. Replace this mapping when the final fault map exists. */
static uint32_t Safety_GetCriticalFaults(const SharedSnapshot_t *snapshot)
{
    return snapshot->alarm.alarm_bits;
}

static void Safety_CancelRecoveryTimer(SafetyTaskContext_t *ctx)
{
    ctx->recovery_timer_active = false;
}

static void Safety_DetectFaults(SafetyTaskContext_t *ctx)
{
    if (!AppTask_ReadSnapshot(&ctx->runtime)) { return; }

    const uint32_t candidates = Safety_GetCriticalFaults(&ctx->runtime.snapshot);
    if (candidates != 0U) {
        /* Any recurring alarm cancels a pending automatic recovery. */
        Safety_CancelRecoveryTimer(ctx);
    }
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

static void Safety_ClearRecoveredFaults(SafetyTaskContext_t *ctx)
{
    const SharedSnapshot_t *snapshot = &ctx->runtime.snapshot;
    const uint32_t active = Safety_GetCriticalFaults(snapshot);
    const uint32_t latched = snapshot->fault.latched_bits;

    if (latched == 0U || active != 0U || ctx->pending_fault_bits != 0U) {
        Safety_CancelRecoveryTimer(ctx);
        return;
    }

    const uint32_t now_tick = osKernelGetTickCount();
    if (!ctx->recovery_timer_active) {
        ctx->recovery_started_tick = now_tick;
        ctx->recovery_timer_active = true;
        debug_printf("[SAFETY] recovery started\r\n");
        return;
    }

    const uint32_t stable_ticks =
        (SAFETY_FAULT_CLEAR_STABLE_MS * osKernelGetTickFreq()) / 1000U;
    if ((uint32_t)(now_tick - ctx->recovery_started_tick) < stable_ticks) {
        return;
    }

    /* Clear only after every critical alarm has remained absent for the
     * stability interval. Safety remains the sole owner of this operation. */
    if (!SharedData_ClearFault(latched)) {
        ++ctx->runtime.status.failures;
        return;
    }

    debug_printf("[SAFETY] fault auto-cleared bits=0x%08" PRIX32 "\r\n", latched);
    Safety_CancelRecoveryTimer(ctx);
    /* Wake MSM so ModuleFault can begin its recovery sequence. */
    ctx->notify_targets |= APP_TASK_BIT(APP_TASK_MSM);
}

static void Safety_NotifyMsm(SafetyTaskContext_t *ctx)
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
        Safety_ClearRecoveredFaults(&ctx);
        Safety_NotifyMsm(&ctx);

        AppTask_PublishStatus(&ctx.runtime, APP_TASK_SAFETY);
        AppTask_WaitEvents(&ctx.runtime, APP_EVT_MSM_STATE | SAFETY_EVT_ALARM, 10U);
    }
}
