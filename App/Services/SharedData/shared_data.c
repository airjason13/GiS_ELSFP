#include "shared_data.h"
#include "platform_rtos.h"
#include "cmsis_os2.h"
#include <stddef.h>

#define SHARED_LOCK_TIMEOUT_MS 10U
static PlatformMutex_t shared_mutex;
static SharedSnapshot_t shared;

/* Applied once before tasks start. Unlisted members use C's zero defaults. */
static const SharedSnapshot_t shared_defaults = {
    .module = {
        .state = 0U,
        .broadcast_sequence = 0U,
        .power = SHARED_POWER_UNKNOWN,
        .published = false
    },
    .tec = {
        .temperature_mdegC = 0,
        .current_mA = 0,
        .measurement_available = false
    },
    .alarm = {
        .alarm_bits = 0U,
        .warning_bits = 0U,
        .evaluated = false
    },
    .fault = {
        .latched_bits = 0U,
        .reported = false
    },
    .revision = 0U
};

bool SharedData_Init(void)
{
    /* Startup only. Repeated init preserves current runtime data. */
    if (shared_mutex != NULL) { return true; }

    shared_mutex = PlatformMutex_Create("SharedData");
    if (shared_mutex == NULL) { return false; }

    shared = shared_defaults;
    return true;
}

bool SharedData_UpdateModule(const ModuleStatus_t *value)
{
    if (value == NULL || !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }
    shared.module = *value;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_UpdateLaserMeasured(uint8_t lane, const LaserTelemetry_t *value)
{
    if (lane >= LASER_LANE_COUNT || value == NULL || !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }
    shared.laser[lane].measured = *value;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

/******************************************************************************
* Function : SharedData_UpdateAllLaserMeasured
* Arthur: Venom
* Purpose: Update measured optical power and bias telemetry for all 8 lanes under one lock
* parameter: const LaserTelemetry_t samples[LASER_LANE_COUNT] -> bool
* memo: None
**********************************************************************************/
bool SharedData_UpdateAllLaserMeasured(const LaserTelemetry_t samples[LASER_LANE_COUNT])
{
    if (samples == NULL || !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }
    for (unsigned lane = 0; lane < LASER_LANE_COUNT; ++lane) {
        shared.laser[lane].measured = samples[lane];
    }
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_UpdateTec(const TecTelemetry_t *value)
{
    if (value == NULL || !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }
    shared.tec = *value;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_UpdateAlarm(const AlarmStatus_t *value)
{
    if (value == NULL || !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }
    shared.alarm = *value;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_GetSnapshot(SharedSnapshot_t *snapshot)
{
    if (snapshot == NULL || !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }
    *snapshot = shared;
    return PlatformMutex_Unlock(shared_mutex);
}

static bool UpdateFault(uint32_t bits, bool clear)
{
    if (!PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) {
        return false;
    }
    if (clear) { shared.fault.latched_bits &= ~bits; }
    else { shared.fault.latched_bits |= bits; }
    shared.fault.reported = true;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_LatchFault(uint32_t bits)
{
    return UpdateFault(bits, false);
}
bool SharedData_ClearFault(uint32_t bits)
{
    return UpdateFault(bits, true);
}

bool SharedData_UpdateTask(AppTaskId_t owner, const TaskSharedStatus_t *value)
{
    if ((unsigned)owner >= APP_TASK_COUNT || value == NULL ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) { return false; }
    shared.task[owner] = *value;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_UpdateCommandResult(AppTaskId_t owner, const ControlResultMsg_t *result)
{
    if ((unsigned)owner >= APP_TASK_COUNT || result == NULL ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) { return false; }
    shared.result[owner].message = *result;
    shared.result[owner].available = true;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_SetLaserRequestedEnable(uint8_t lane_mask, bool enable)
{
    if (lane_mask==0U) { return false; }
    if (!PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) { return false; }
    /* Update every selected lane under one lock. */
    for (unsigned lane=0; lane<LASER_LANE_COUNT; ++lane) {
        if ((lane_mask & (1U<<lane))==0U) { continue; }
        shared.laser[lane].requested.enable=enable;
    }
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

/******************************************************************************
* Function : SharedData_SetLaserActualEnable
* Arthur: Venom
* Purpose: Update confirmed operating status for multiple laser lanes under one lock
* parameter: uint8_t lane_mask, bool enable -> bool
* memo: None
**********************************************************************************/
bool SharedData_SetLaserActualEnable(uint8_t lane_mask, bool enable)
{
    if (lane_mask == 0U) { return false; }
    if (!PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) { return false; }
    for (unsigned lane = 0; lane < LASER_LANE_COUNT; ++lane) {
        if ((lane_mask & (1U << lane)) == 0U) { continue; }
        shared.laser[lane].actual.enabled = enable;
        shared.laser[lane].actual.apc_active = enable;
        shared.laser[lane].actual.confirmed = true;
    }
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_SetLaserRequestedBias(uint8_t lane_mask, int32_t bias_uA)
{
    if (lane_mask==0U || bias_uA<0) { return false; }
    if (!PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) { return false; }
    /* Update every selected lane under one lock. */
    for (unsigned lane=0; lane<LASER_LANE_COUNT; ++lane) {
        if ((lane_mask & (1U<<lane))==0U) { continue; }
        shared.laser[lane].requested.bias_uA=bias_uA;
    }
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_SetLaserRequestedPower(uint8_t lane_mask, int32_t power_uW)
{
    if (lane_mask==0U || power_uW<0) { return false; }
    if (!PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) { return false; }
    /* Update every selected lane under one lock. */
    for (unsigned lane=0; lane<LASER_LANE_COUNT; ++lane) {
        if ((lane_mask & (1U<<lane))==0U) { continue; }
        shared.laser[lane].requested.power_uW=power_uW;
    }
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_SetLaserRequestedApc(uint8_t lane_mask, bool enable)
{
    if (lane_mask==0U) { return false; }
    if (!PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) { return false; }
    /* Update every selected lane under one lock. */
    for (unsigned lane=0; lane<LASER_LANE_COUNT; ++lane) {
        if ((lane_mask & (1U<<lane))==0U) { continue; }
        shared.laser[lane].requested.apc=enable;
    }
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}

bool SharedData_GetLaserLane(uint8_t lane, LaserLaneData_t *value)
{
    if (lane>=LASER_LANE_COUNT || value==NULL ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) { return false; }
    *value=shared.laser[lane];
    return PlatformMutex_Unlock(shared_mutex);
}
bool SharedData_UpdateLaserActual(uint8_t lane, const LaserStatus_t *value)
{
    if (lane>=LASER_LANE_COUNT || value==NULL ||
        !PlatformMutex_Lock(shared_mutex, SHARED_LOCK_TIMEOUT_MS)) { return false; }
    shared.laser[lane].actual=*value;
    ++shared.revision;
    return PlatformMutex_Unlock(shared_mutex);
}
