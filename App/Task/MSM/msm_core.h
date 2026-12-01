#ifndef MSM_CORE_H
#define MSM_CORE_H

#include <stdbool.h>
#include <stdint.h>

/* Internal values, NOT CMIS register encodings. */
typedef enum {
    MSM_RESETTING = 0,
    MSM_RESET,
    MSM_MGMT_INIT,
    MSM_MODULE_LOW_PWR,
    MSM_MODULE_PWR_UP,
    MSM_MODULE_READY,
    MSM_MODULE_PWR_DN,
    MSM_MODULE_FAULT,
    MSM_STATE_COUNT
} MsmState_t;

typedef struct {
    bool reset;
    bool fault;
    bool low_power;
    bool low_power_exit; /* LowPwrExS: low-power request while ModuleReady. */
    bool operation_done;
} MsmSignals_t;

typedef struct {
    void (*enter)(void *user, MsmState_t state);
    void (*exit)(void *user, MsmState_t state);
} MsmOps_t;

typedef struct {
    MsmState_t state;
    MsmOps_t ops;
    void *user;
} MsmCore_t;

/* Single owner: call only from MsmTask. Operations must not block/reenter.
 * Initial state is Resetting. One transition at most per Step call.
 * Supply operation_done as a one-shot completion for the current operation. */
void MsmCore_Init(MsmCore_t *msm, const MsmOps_t *ops, void *user);
bool MsmCore_Step(MsmCore_t *msm, const MsmSignals_t *signals_in);
/* Bypasses transition rules; use Step for normal operation.
 * Selecting the same state deliberately runs exit/enter again (test behavior). */
bool MsmCore_ChangeState(MsmCore_t *msm, MsmState_t next);
const char *MsmCore_StateName(MsmState_t state);

#endif
