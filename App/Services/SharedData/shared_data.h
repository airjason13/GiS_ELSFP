#ifndef SHARED_DATA_H
#define SHARED_DATA_H
#include <stdbool.h>
#include <stdint.h>
#include "task_ids.h"
#include "app_msg_types.h"

/* ========== MSM Shared Memory ========== */
typedef enum { SHARED_POWER_UNKNOWN=0, SHARED_POWER_LOW, SHARED_POWER_HIGH } SharedPower_t;
typedef struct {
    uint32_t state;
    uint32_t broadcast_sequence;
    SharedPower_t power;
    bool published; /* MSM has published module data at least once. */
} ModuleStatus_t;

/* ========== Laser Shared Memory ========== */
/* Requested configuration; does not indicate actual hardware state. */
typedef struct {
    bool enable;
    int32_t bias_uA;
    int32_t power_uW;
    bool apc;
} LaserRequest_t;
typedef struct {
    int32_t bias_uA;
    int32_t optical_power_uW;
    bool measurement_available; /* Laser measurement is available. */
} LaserTelemetry_t;
typedef struct {
    bool enabled;
    bool apc_active;
    bool confirmed; /* Laser Task confirmed the actual operating state. */
} LaserStatus_t;
typedef struct {
    LaserRequest_t requested; /* Requested settings. */
    LaserStatus_t actual; /* Confirmed operating state. */
    LaserTelemetry_t measured; /* Measured current and power. */
} LaserLaneData_t;

/* ========== Thermal Shared Memory ========== */
/* Two independent TEC controllers regulate the two laser/TEC sensors.
 * A separate sensor reports the module temperature. */
#define THERMAL_AVAILABLE_TEC_TEMPERATURE(index) (1U << (index))
#define THERMAL_AVAILABLE_TEC_CURRENT(index)     (1U << (THERMAL_TEC_COUNT + (index)))
#define THERMAL_AVAILABLE_MODULE_TEMPERATURE (1U << (2U * THERMAL_TEC_COUNT))

typedef struct {
    int32_t tec_temperature_mdegC[THERMAL_TEC_COUNT];
    int32_t tec_current_mA[THERMAL_TEC_COUNT];
    int32_t module_temperature_mdegC;
    uint8_t available_mask; /* A bit is set only after its measurement is published. */
} ThermalTelemetry_t;

/* ========== DDM Shared Memory ========== */
typedef struct {
    uint32_t alarm_bits;
    uint32_t warning_bits;
} AlarmStatus_t;

/* ========== Safety Shared Memory ========== */
typedef struct {
    uint32_t latched_bits;
    bool reported; /* Safety Task has published the fault latch state. */
} FaultStatus_t;

/* ========== Command Result Shared Memory ========== */
typedef struct {
    ControlResultMsg_t message;
    bool available; /* HostMgmt stored a command result for this requester. */
} CommandResultStatus_t;

/* ========== Task Runtime Shared Memory ========== */
typedef struct {
    uint32_t iterations;
    uint32_t last_events;
    uint32_t observed_module_state;
    uint32_t module_event_sequence;
    uint32_t failures;
    bool published; /* Owning Task has published runtime data. */
} TaskSharedStatus_t;

/* ========== Shared Memory Snapshot ========== */
typedef struct {
    /* HostMgmt writes completion mailboxes; one outstanding command per source. */
    CommandResultStatus_t result[APP_TASK_COUNT];
    /* Every task publishes its own runtime monitor slot. */
    TaskSharedStatus_t task[APP_TASK_COUNT];
    /* MSM publishes module state and power mode. */
    ModuleStatus_t module;
    /* LaserAPC publishes request, confirmed state, and measurements per lane. */
    LaserLaneData_t laser[LASER_LANE_COUNT];
    /* ThermalTEC publishes dual-TEC and module temperature telemetry. */
    ThermalTelemetry_t thermal;
    AlarmStatus_t alarm;
    FaultStatus_t fault;
    uint32_t revision;
} SharedSnapshot_t;

/* Init once before tasks run. It applies centralized safe defaults: Laser
 * requests disabled, unknown module power, and unavailable runtime data.
 * Remaining APIs are task-only, use a finite 10 ms mutex wait, and return
 * false on NULL/uninitialized/lock failure. Never use failed read output.
 * No internal pointers escape. Writers must obey ownership by convention:
 * Module: MSM; Laser: LaserAPC; TEC: ThermalTEC; Alarm: Supervision;
 * Fault: Safety only. Write APIs verify the current RTOS task and reject
 * calls from a non-owner. */
bool SharedData_Init(void);
bool SharedData_GetLaserLane(uint8_t lane, LaserLaneData_t *value);
bool SharedData_UpdateLaserActual(uint8_t lane, const LaserStatus_t *value);
/* Host only. Result header.source identifies the worker, owner the requester. */
bool SharedData_UpdateCommandResult(AppTaskId_t owner, const ControlResultMsg_t *result);
/* Caller writes only its own task slot. Ownership is a code convention. */
bool SharedData_UpdateTask(AppTaskId_t owner, const TaskSharedStatus_t *value);
bool SharedData_UpdateModule(const ModuleStatus_t *value);
bool SharedData_UpdateLaserMeasured(uint8_t lane, const LaserTelemetry_t *value);
bool SharedData_UpdateAllLaserMeasured(const LaserTelemetry_t samples[LASER_LANE_COUNT]);
/* Laser Task only: atomic configuration field updates after queue dispatch. */
bool SharedData_SetLaserRequestedEnable(uint8_t lane_mask, bool enable);
bool SharedData_SetLaserActualEnable(uint8_t lane_mask, bool enable);
bool SharedData_SetLaserRequestedBias(uint8_t lane_mask, int32_t bias_uA);
bool SharedData_SetLaserRequestedPower(uint8_t lane_mask, int32_t power_uW);
bool SharedData_SetLaserRequestedApc(uint8_t lane_mask, bool enable);
bool SharedData_UpdateThermal(const ThermalTelemetry_t *value);
bool SharedData_UpdateAlarm(const AlarmStatus_t *value);
bool SharedData_GetSnapshot(SharedSnapshot_t *snapshot);
/* Safety must first make hardware safe; publication is not the interlock.
 * On failure retain pending fault bits and retry. Clear only after Safety
 * validates recovery; a Host reset request must not call Clear directly. */
bool SharedData_LatchFault(uint32_t bits);
bool SharedData_ClearFault(uint32_t bits);
#endif
