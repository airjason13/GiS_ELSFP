#include "task_runtime.h"
#include "cmsis_os2.h"
#include "platform_log.h"
#include "msm_core.h"
#include <inttypes.h>

static const char *const task_names[APP_TASK_COUNT] = {
    [APP_TASK_HOST]="HostMgmt", [APP_TASK_MSM]="MSM",
    [APP_TASK_LASER]="LaserAPC", [APP_TASK_TEC]="ThermalTEC",
    [APP_TASK_DDM]="SupervisionDDM", [APP_TASK_SAFETY]="Safety",
    [APP_TASK_STORAGE]="Storage", [APP_TASK_CMD]="Cmd"
};
bool AppTask_ReadSnapshot(AppTaskRuntime_t *ctx)
{
    ++ctx->status.iterations;
    if (!SharedData_GetSnapshot(&ctx->snapshot)) {
        ++ctx->status.failures;
        return false;
    }
    if (ctx->snapshot.module.valid) {
        ctx->status.observed_module_state = ctx->snapshot.module.state;
        if (ctx->module_event_pending) {
            ctx->status.module_event_sequence = ctx->snapshot.module.broadcast_sequence;
            ctx->module_event_pending = false;
            ctx->msm_sync_log_pending = true;
        }
    }
    return true;
}
void AppTask_PublishStatus(AppTaskRuntime_t *ctx, AppTaskId_t owner)
{
    if (ctx->msm_sync_log_pending) {
        if ((unsigned)owner<APP_TASK_COUNT) {
            debug_printf("[MSM SYNC] %s: state=%s (%" PRIu32 ") seq=%" PRIu32 "\r\n",
                         task_names[owner],
                         MsmCore_StateName((MsmState_t)ctx->status.observed_module_state),
                         ctx->status.observed_module_state, ctx->status.module_event_sequence);
        }
        ctx->msm_sync_log_pending=false;
    }
    ctx->status.sample_tick = osKernelGetTickCount();
    ctx->status.valid = true;
    if (!SharedData_UpdateTask(owner, &ctx->status)) { ++ctx->status.failures; }
}
void AppTask_WaitEvents(AppTaskRuntime_t *ctx, uint32_t mask, uint32_t timeout_ms)
{
    PlatformEventStatus_t result = PlatformEvent_Wait(mask, timeout_ms, &ctx->events);
    if (result == PLATFORM_EVENT_OK) {
        ctx->status.last_events = ctx->events;
        ctx->module_event_pending |= (ctx->events & APP_EVT_MSM_STATE) != 0U;
    }
    else if (result != PLATFORM_EVENT_TIMEOUT) {
        ++ctx->status.failures;
        osDelay(1); /* Avoid a runaway loop if an invalid context/config occurs. */
    }
}
