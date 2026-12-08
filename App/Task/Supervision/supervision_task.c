#include "supervision_task.h"
#include "global_def.h"

typedef struct {
    AppTaskRuntime_t runtime;
    AlarmStatus_t last_alarm;
    bool alarm_published;
    bool safety_notify_pending;
} SupervisionTaskContext_t;

static bool Supervision_MagnitudeAbove(int32_t value, int32_t limit)
{
    return value > limit || value < -limit;
}

static bool Supervision_ThermalAvailable(const ThermalTelemetry_t *thermal, uint8_t flag)
{
    return (thermal->available_mask & flag) != 0U;
}

static void Supervision_EvaluateThermal(const ThermalTelemetry_t *thermal, AlarmStatus_t *alarm)
{
    for (uint8_t index = 0U; index < THERMAL_TEC_COUNT; ++index) {
        if (Supervision_ThermalAvailable(
                thermal, THERMAL_AVAILABLE_TEC_TEMPERATURE(index))) {
            const int32_t temperature = thermal->tec_temperature_mdegC[index];
            if (temperature >= DDM_TEC_TEMP_ALARM_MDEGC) {
                alarm->alarm_bits |= DDM_BIT_TEC_TEMP(index);
            } else if (temperature >= DDM_TEC_TEMP_WARNING_MDEGC) {
                alarm->warning_bits |= DDM_BIT_TEC_TEMP(index);
            }
        }

        if (Supervision_ThermalAvailable(thermal, THERMAL_AVAILABLE_TEC_CURRENT(index))) {
            const int32_t current = thermal->tec_current_mA[index];
            if (Supervision_MagnitudeAbove(current, DDM_TEC_CURRENT_ALARM_MA)) {
                alarm->alarm_bits |= DDM_BIT_TEC_CURRENT(index);
            } else if (Supervision_MagnitudeAbove(current, DDM_TEC_CURRENT_WARNING_MA)) {
                alarm->warning_bits |= DDM_BIT_TEC_CURRENT(index);
            }
        }
    }

    if (Supervision_ThermalAvailable(thermal, THERMAL_AVAILABLE_MODULE_TEMPERATURE)) {
        const int32_t temperature = thermal->module_temperature_mdegC;
        if (temperature >= DDM_MODULE_TEMP_ALARM_MDEGC) {
            alarm->alarm_bits |= DDM_BIT_MODULE_TEMP;
        } else if (temperature >= DDM_MODULE_TEMP_WARNING_MDEGC) {
            alarm->warning_bits |= DDM_BIT_MODULE_TEMP;
        }
    }
}

static void Supervision_EvaluateLaserLane(const LaserLaneData_t *laser, uint8_t lane,
                                          AlarmStatus_t *alarm)
{
    if (!laser->actual.enabled || !laser->measured.measurement_available) { return; }

    if (laser->measured.bias_uA >= DDM_LASER_BIAS_ALARM_UA) {
        alarm->alarm_bits |= DDM_BIT_LASER_BIAS(lane);
    } else if (laser->measured.bias_uA >= DDM_LASER_BIAS_WARNING_UA) {
        alarm->warning_bits |= DDM_BIT_LASER_BIAS(lane);
    }

    if (laser->measured.optical_power_uW <= DDM_LASER_POWER_ALARM_UW) {
        alarm->alarm_bits |= DDM_BIT_LASER_POWER(lane);
    } else if (laser->measured.optical_power_uW <= DDM_LASER_POWER_WARNING_UW) {
        alarm->warning_bits |= DDM_BIT_LASER_POWER(lane);
    }
}

static void Supervision_EvaluateAlarm(const SharedSnapshot_t *snapshot, AlarmStatus_t *alarm)
{
    *alarm = (AlarmStatus_t){0};
    Supervision_EvaluateThermal(&snapshot->thermal, alarm);
    for (uint8_t lane = 0U; lane < LASER_LANE_COUNT; ++lane) {
        Supervision_EvaluateLaserLane(&snapshot->laser[lane], lane, alarm);
    }
}

static void Supervision_PublishAlarm(SupervisionTaskContext_t *ctx)
{
    if (!AppTask_ReadSnapshot(&ctx->runtime)) { return; }

    AlarmStatus_t alarm = {0};
    Supervision_EvaluateAlarm(&ctx->runtime.snapshot, &alarm);

    const bool alarm_changed = !ctx->alarm_published ||
        alarm.alarm_bits != ctx->last_alarm.alarm_bits;

    if (!SharedData_UpdateAlarm(&alarm)) {
        ++ctx->runtime.status.failures;
        return;
    }

    ctx->last_alarm = alarm;
    ctx->alarm_published = true;
    ctx->safety_notify_pending |= alarm_changed;
}

static void Supervision_NotifySafety(SupervisionTaskContext_t *ctx)
{
    if (!ctx->safety_notify_pending) { return; }

    /* Safety decides whether the new alarm must become a latched fault. */
    if (AppEvents_Notify(APP_TASK_SAFETY, SAFETY_EVT_ALARM)) {
        ctx->safety_notify_pending = false;
    } else {
        ++ctx->runtime.status.failures;
    }
}

void SupervisionTask_Run(void *argument)
{
    (void)argument;
    static SupervisionTaskContext_t ctx;
    for (;;) {
        Supervision_PublishAlarm(&ctx);
        Supervision_NotifySafety(&ctx);

        AppTask_PublishStatus(&ctx.runtime, APP_TASK_DDM);
        AppTask_WaitEvents(&ctx.runtime, APP_EVT_MSM_STATE, 500U);
    }
}
