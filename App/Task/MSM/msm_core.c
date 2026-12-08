#include "msm_core.h"
#include <stddef.h>

void MsmCore_Init(MsmCore_t *msm, const MsmOps_t *ops, void *user)
{
    if (msm == NULL) {
        return;
    }
    *msm = (MsmCore_t){
        .state = MSM_RESETTING,
        .user = user
    };
    if (ops != NULL) {
        msm->ops = *ops;
    }
    if (msm->ops.enter != NULL) {
        msm->ops.enter(user, msm->state);
    }
}

/* Shared by normal transitions and explicit test selections. */
bool MsmCore_ChangeState(MsmCore_t *msm, MsmState_t next)
{
    if (msm == NULL || (unsigned)next >= MSM_STATE_COUNT) {
        return false;
    }
    if (msm->ops.exit != NULL) {
        msm->ops.exit(msm->user, msm->state);
    }
    msm->state = next;
    if (msm->ops.enter != NULL) {
        msm->ops.enter(msm->user, msm->state);
    }
    return true;
}

/* LowPwrExS is an internal MSM transition condition. ELSFP has no DPSM yet,
 * so an asserted Host LowPwrS is sufficient to start the power-down path. */
static bool MsmCore_LowPowerExitActive(const MsmSignals_t *signals_in)
{
    return signals_in->request.low_power;
}

/* Transition rules only; hardware actions belong to the entry/exit hooks. */
bool MsmCore_Step(MsmCore_t *msm, const MsmSignals_t *signals_in)
{
    if ((msm == NULL) || (signals_in == NULL)) {
        return false;
    }
    MsmState_t next = msm->state;
    switch (msm->state) {
    case MSM_RESETTING:
        if (signals_in->completion.reset) { next = MSM_RESET; }
        break;
    case MSM_RESET:
        if (!signals_in->request.reset) { next = MSM_MGMT_INIT; }
        break;
    case MSM_MGMT_INIT:
        if (signals_in->request.reset) { next = MSM_RESETTING; }
        else if (signals_in->fault_active) { next = MSM_MODULE_FAULT; }
        else if (signals_in->completion.mgmt_init) { next = MSM_MODULE_LOW_PWR; }
        break;
    case MSM_MODULE_LOW_PWR:
        if (signals_in->request.reset) { next = MSM_RESETTING; }
        else if (signals_in->fault_active) { next = MSM_MODULE_FAULT; }
        else if (!signals_in->request.low_power) { next = MSM_MODULE_PWR_UP; }
        break;
    case MSM_MODULE_PWR_UP:
        if (signals_in->request.reset) { next = MSM_RESETTING; }
        else if (signals_in->fault_active) { next = MSM_MODULE_FAULT; }
        else if (signals_in->request.low_power) { next = MSM_MODULE_PWR_DN; }
        else if (signals_in->completion.power_up) { next = MSM_MODULE_READY; }
        break;
    case MSM_MODULE_READY:
        if (signals_in->request.reset) { next = MSM_RESETTING; }
        else if (signals_in->fault_active) { next = MSM_MODULE_FAULT; }
        else if (MsmCore_LowPowerExitActive(signals_in)) { next = MSM_MODULE_PWR_DN; }
        break;
    case MSM_MODULE_PWR_DN:
        if (signals_in->request.reset) { next = MSM_RESETTING; }
        else if (signals_in->fault_active) { next = MSM_MODULE_FAULT; }
        else if (signals_in->completion.power_down) { next = MSM_MODULE_LOW_PWR; }
        break;
    case MSM_MODULE_FAULT:
        /* Safety owns the latch. Once it clears after verified recovery,
         * restart the normal initialization sequence. */
        if (signals_in->request.reset || !signals_in->fault_active) {
            next = MSM_RESETTING;
        }
        break;
    default:
        next = MSM_MODULE_FAULT;
        break;
    }

    if (next == msm->state) {
        return false;
    }
    return MsmCore_ChangeState(msm, next);
}

const char *MsmCore_StateName(MsmState_t state)
{
    static const char *const names[MSM_STATE_COUNT] = {
        "Resetting", "Reset", "MgmtInit", "ModuleLowPwr",
        "ModulePwrUp", "ModuleReady", "ModulePwrDn", "ModuleFault"
    };
    return ((unsigned)state < MSM_STATE_COUNT) ? names[state] : "Invalid";
}
