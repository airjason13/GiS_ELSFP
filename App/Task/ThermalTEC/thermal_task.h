#ifndef APP_THERMAL_TASK_H
#define APP_THERMAL_TASK_H

#include <stdbool.h>
#include <stdint.h>
#include "task_ids.h"

/* Submit telemetry through Host arbitration. TEC index is zero-based. */
bool ThermalTask_SetTecTemperature(uint8_t tec_index, int32_t temperature_mdegC,
                                   AppTaskId_t source, uint32_t request_id);
bool ThermalTask_SetTecCurrent(uint8_t tec_index, int32_t current_mA,
                               AppTaskId_t source, uint32_t request_id);
bool ThermalTask_SetModuleTemperature(int32_t temperature_mdegC,
                                      AppTaskId_t source, uint32_t request_id);

/* Runs in the existing CubeMX-created task; does not return. */
void ThermalTask_Run(void *argument);

#endif /* APP_THERMAL_TASK_H */
