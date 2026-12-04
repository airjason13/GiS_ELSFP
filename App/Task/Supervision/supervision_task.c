#include "supervision_task.h"
#include "global_def.h"

/******************************************************************************
* Function : Ddm_Evaluate
* Arthur: Venom
* Purpose: Evaluate analog telemetry thresholds for alarm and warning limits
* parameter: const SharedSnapshot_t *snapshot, AlarmStatus_t *alarm -> void
* memo: Implements 50.0 C high-temperature alarm and 45.0 C warning limits
**********************************************************************************/
static void Ddm_Evaluate(const SharedSnapshot_t *snapshot, AlarmStatus_t *alarm)
{
    alarm->evaluated = false;
    alarm->alarm_bits = 0U;
    alarm->warning_bits = 0U;

    if (snapshot->tec.measurement_available) {
        alarm->evaluated = true;
        if (snapshot->tec.temperature_mdegC >= 50000) {
            alarm->alarm_bits |= (1U << 0); /* Temperature High Alarm (>50.0 C) */
        } else if (snapshot->tec.temperature_mdegC >= 45000) {
            alarm->warning_bits |= (1U << 0); /* Temperature High Warning (>45.0 C) */
        }
    }
}

void SupervisionTask_Run(void *argument)
{
    (void)argument;
    static AppTaskRuntime_t ctx;
    AlarmStatus_t last = {0};
    bool published = false, notify_pending = false;
    for (;;) {
        if (AppTask_ReadSnapshot(&ctx)) {
            AlarmStatus_t alarm = {0};
            Ddm_Evaluate(&ctx.snapshot, &alarm);
            /* TODO: real thresholds/hysteresis before production use.
             * Until thresholds are implemented, alarm remains unevaluated. */
            const bool changed = !published || alarm.evaluated != last.evaluated ||
                alarm.alarm_bits != last.alarm_bits || alarm.warning_bits != last.warning_bits;
            if (SharedData_UpdateAlarm(&alarm)) {
                last = alarm; published = true;
                notify_pending |= changed;
            } else { ++ctx.status.failures; }
        }
        if (notify_pending) {
            if (AppEvents_Notify(APP_TASK_HOST, HOST_EVT_STATUS)) { notify_pending=false; }
            else { ++ctx.status.failures; }
        }
        AppTask_PublishStatus(&ctx, APP_TASK_DDM);
        AppTask_WaitEvents(&ctx, APP_EVT_MSM_STATE, 500U);
    }
}
