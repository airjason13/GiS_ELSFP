#ifndef MSM_CORE_H
#define MSM_CORE_H

#include <stdbool.h>
#include <stdint.h>

/* Internal values, NOT CMIS register encodings. */
typedef enum {
    MSM_RESETTING = 0,
    MSM_RESET,
    MSM_MGMT_INIT,
    MSM_MODULE_LOW_PWR,/*CMIS Mapping*/
    MSM_MODULE_PWR_UP,/*CMIS Mapping*/
    MSM_MODULE_READY,/*CMIS Mapping*/
    MSM_MODULE_PWR_DN,/*CMIS Mapping*/
    MSM_MODULE_FAULT,/*CMIS Mapping*/
    MSM_STATE_COUNT
} MsmState_t;

typedef struct {
    bool reset;      /* MsmOps reset action completed. */
    bool mgmt_init;  /* MsmOps management initialization completed. */
    bool power_up;   /* MsmOps power-up action completed. */
    bool power_down; /* MsmOps power-down action completed. */
} MsmActionCompletion_t;

typedef struct {
    bool reset;      /* Software request to restart MSM -> ResetS. */
    bool low_power;  /* Host / CMIS -> LowPwrS. */
    bool power_down; /* MSM condition -> LowPwrExS; safe to leave Ready. */
} MsmRequest_t;

typedef struct {
	bool fault_active;             /* SafetyTask / hardware protection -> FaultS. */
    MsmRequest_t request;
    MsmActionCompletion_t completion;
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
 * Initial state is Resetting. One transition at most per Step call. */
void MsmCore_Init(MsmCore_t *msm, const MsmOps_t *ops, void *user);
bool MsmCore_Step(MsmCore_t *msm, const MsmSignals_t *signals_in);
/* Bypasses transition rules; use Step for normal operation.
 * Selecting the same state deliberately runs exit/enter again (test behavior). */
bool MsmCore_ChangeState(MsmCore_t *msm, MsmState_t next);
const char *MsmCore_StateName(MsmState_t state);

#endif
