#include "shared_data.h"
#include "app_events.h"
#include "platform_rtos.h"
#include <stddef.h>

#define SHARED_LOCK_TIMEOUT_MS 10U

/* ==================== Private State ==================== */

static PlatformMutex_t shared_mutex;
static SharedSnapshot_t shared;

/* Reject writes from every task except the owner of the Shared Data section. */
static bool SharedData_RequireOwner(AppTaskId_t owner)
{
    return AppEvents_IsCurrentTask(owner);
}

/* Applied once before tasks start. Unlisted members use C's zero defaults. */
static const SharedSnapshot_t shared_defaults = {
    .module = {
        .state = 0U,
        .broadcast_sequence = 0U,
        .power = SHARED_POWER_UNKNOWN,
        .published = false
    },
    .thermal = {
        .tec_temperature_mdegC = {0},
        .tec_current_mA = {0},
        .module_temperature_mdegC = 0,
        .available_mask = 0U
    },
    .alarm = {
        .alarm_bits = 0U,
        .warning_bits = 0U
    },
    .fault = {
        .latched_bits = 0U,
        .reported = false
    },
    .revision = 0U
};

/* ==================== Initialization ==================== */

bool SharedData_Init(void)
{
    /* Startup only. Repeated init preserves current runtime data. */
    if (shared_mutex != NULL) {
        return true;
    }

    shared_mutex = PlatformMutex_Create("SharedData");
    if (shared_mutex == NULL) {
        return false;
    }

    shared = shared_defaults;
    return true;
}

/* ==================== Read Access ==================== */

bool SharedData_GetSnapshot(SharedSnapshot_t *snapshot)
{
    if (snapshot == NULL ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    *snapshot = shared;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_GetLaserLane(uint8_t lane, LaserLaneData_t *value)
{
    if (lane >= LASER_LANE_COUNT || value == NULL ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    *value = shared.laser[lane];
    return PlatformMutex_Unlock(shared_mutex);
}

/* ==================== MSM Data ==================== */

bool SharedData_UpdateModule(const ModuleStatus_t *value)
{
    if (!SharedData_RequireOwner(APP_TASK_MSM) || value == NULL ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    shared.module = *value;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

/* ==================== Laser Data ==================== */

bool SharedData_SetLaserRequestedEnable(uint8_t lane_mask, bool enable)
{
    if (!SharedData_RequireOwner(APP_TASK_LASER) || lane_mask == 0U ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    for (unsigned lane = 0U; lane < LASER_LANE_COUNT; ++lane) {
        if ((lane_mask & (1U << lane)) != 0U) {
            shared.laser[lane].requested.enable = enable;
        }
    }

    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_SetLaserActualEnable(uint8_t lane_mask, bool enable)
{
    if (!SharedData_RequireOwner(APP_TASK_LASER) || lane_mask == 0U ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    for (unsigned lane = 0U; lane < LASER_LANE_COUNT; ++lane) {
        if ((lane_mask & (1U << lane)) != 0U) {
            shared.laser[lane].actual.enabled = enable;
            shared.laser[lane].actual.apc_active = enable;
            shared.laser[lane].actual.confirmed = true;
        }
    }

    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_SetLaserRequestedBias(uint8_t lane_mask, int32_t bias_uA)
{
    if (!SharedData_RequireOwner(APP_TASK_LASER) || lane_mask == 0U || bias_uA < 0 ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    for (unsigned lane = 0U; lane < LASER_LANE_COUNT; ++lane) {
        if ((lane_mask & (1U << lane)) != 0U) {
            shared.laser[lane].requested.bias_uA = bias_uA;
        }
    }

    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_SetLaserRequestedPower(uint8_t lane_mask, int32_t power_uW)
{
    if (!SharedData_RequireOwner(APP_TASK_LASER) || lane_mask == 0U || power_uW < 0 ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    for (unsigned lane = 0U; lane < LASER_LANE_COUNT; ++lane) {
        if ((lane_mask & (1U << lane)) != 0U) {
            shared.laser[lane].requested.power_uW = power_uW;
        }
    }

    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_SetLaserRequestedApc(uint8_t lane_mask, bool enable)
{
    if (!SharedData_RequireOwner(APP_TASK_LASER) || lane_mask == 0U ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    for (unsigned lane = 0U; lane < LASER_LANE_COUNT; ++lane) {
        if ((lane_mask & (1U << lane)) != 0U) {
            shared.laser[lane].requested.apc = enable;
        }
    }

    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_UpdateLaserActual(uint8_t lane, const LaserStatus_t *value)
{
    if (!SharedData_RequireOwner(APP_TASK_LASER) || lane >= LASER_LANE_COUNT ||
        value == NULL || !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    shared.laser[lane].actual = *value;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_UpdateLaserMeasured(uint8_t lane, const LaserTelemetry_t *value)
{
    if (!SharedData_RequireOwner(APP_TASK_LASER) || lane >= LASER_LANE_COUNT ||
        value == NULL || !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    shared.laser[lane].measured = *value;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_UpdateAllLaserMeasured(const LaserTelemetry_t samples[LASER_LANE_COUNT])
{
    if (!SharedData_RequireOwner(APP_TASK_LASER) || samples == NULL ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    for (unsigned lane = 0U; lane < LASER_LANE_COUNT; ++lane) {
        shared.laser[lane].measured = samples[lane];
    }

    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

/* ==================== Thermal Data ==================== */

bool SharedData_UpdateThermal(const ThermalTelemetry_t *value)
{
    if (!SharedData_RequireOwner(APP_TASK_TEC) || value == NULL ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    shared.thermal = *value;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

/* ==================== Supervision Data ==================== */

bool SharedData_UpdateAlarm(const AlarmStatus_t *value)
{
    if (!SharedData_RequireOwner(APP_TASK_DDM) || value == NULL ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    shared.alarm = *value;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

/* ==================== Safety Data ==================== */

static bool UpdateFault(uint32_t bits, bool clear)
{
    if (!PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    if (clear) {
        shared.fault.latched_bits &= ~bits;
    } else {
        shared.fault.latched_bits |= bits;
    }

    shared.fault.reported = true;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_LatchFault(uint32_t bits)
{
    return SharedData_RequireOwner(APP_TASK_SAFETY) && UpdateFault(bits, false);
}

bool SharedData_ClearFault(uint32_t bits)
{
    return SharedData_RequireOwner(APP_TASK_SAFETY) && UpdateFault(bits, true);
}

/* ==================== Host Command Results ==================== */

bool SharedData_UpdateCommandResult(AppTaskId_t owner, const ControlResultMsg_t *result)
{
    if (!SharedData_RequireOwner(APP_TASK_HOST) || (unsigned)owner >= APP_TASK_COUNT ||
        result == NULL || !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    shared.result[owner].message = *result;
    shared.result[owner].available = true;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

/* ==================== Task Runtime Data ==================== */

bool SharedData_UpdateTask(AppTaskId_t owner, const TaskSharedStatus_t *value)
{
    if ((unsigned)owner >= APP_TASK_COUNT || !SharedData_RequireOwner(owner) ||
        value == NULL || !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }

    shared.task[owner] = *value;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}
