#ifndef MSM_OPS_H
#define MSM_OPS_H
#include "msm_core.h"

/* Requested hardware mode, not the measured/shared power status. */
typedef enum {
    MSM_POWER_MODE_LOW = 0,
    MSM_POWER_MODE_HIGH
} MsmPowerMode_t;

/* Nonblocking request. Completion must be confirmed separately.
 * Repeated requests must be safe; HIGH must not bypass laser safety interlocks. */
void MsmOps_SetPowerMode(MsmPowerMode_t mode);
/* Returns the last valid mode requested by the MSM state action. */
MsmPowerMode_t MsmOps_GetPowerMode(void);

/* Application/hardware operations, owned by MsmTask. */
void MsmOps_ReadSignals(const MsmCore_t *msm, MsmSignals_t *signals_in);
void MsmOps_Enter(void *user, MsmState_t state);
void MsmOps_Exit(void *user, MsmState_t state);
#endif
