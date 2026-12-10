#include "shared_data_service.h"
#include "shared_data.h"
#include "platform_log.h"
#include <inttypes.h>
#include <stddef.h>

bool SharedDataService_PublishThermal(const ThermalTelemetry_t *sample)
{
    return SharedData_UpdateThermal(sample);
}

bool SharedDataService_PrintSnapshot(void)
{
    static SharedSnapshot_t snapshot;
    if (!SharedData_GetSnapshot(&snapshot)) {
        return false; /* Never consume an unsuccessful read. */
    }
    /* Snapshot copy is complete; logging happens WITHOUT the shared mutex. */
    return debug_printf("[Shared] rev=%" PRIu32 " thermal_available=0x%02X\r\n",
                        snapshot.revision, (unsigned)snapshot.thermal.available_mask) >= 0;
}

bool SharedDataService_PublishFaults(uint32_t *pending_bits, uint32_t new_bits)
{
    if (pending_bits == NULL) { return false; }
    *pending_bits |= new_bits;
    if (*pending_bits == 0U) { return true; }
    if (!SharedData_LatchFault(*pending_bits)) {
        return false; /* Retry later from SafetyTask, without delaying shutdown. */
    }
    *pending_bits = 0U;
    return true;
}
