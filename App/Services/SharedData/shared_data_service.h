#ifndef SHARED_DATA_SERVICE_H
#define SHARED_DATA_SERVICE_H
#include <stdbool.h>
#include <stdint.h>
#include "shared_data.h"
/* Application-facing shared-data helpers. No freshness filtering or delays.
 * Underlying shared-data operations still use their mutex timeout. */
bool SharedDataService_PublishThermal(const ThermalTelemetry_t *sample);
bool SharedDataService_PrintSnapshot(void);
/* Call from SafetyTask only, AFTER hardware protection. Keeps pending bits
 * on lock failure. */
bool SharedDataService_PublishFaults(uint32_t *pending_bits, uint32_t new_bits);
#endif
