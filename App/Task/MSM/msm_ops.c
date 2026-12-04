#include "msm_ops.h"
#include <stddef.h>

static MsmPowerMode_t current_power_mode = MSM_POWER_MODE_LOW;
static MsmActionCompletion_t completion;
/* Persistent requests written by formal Signal APIs and read by MsmTask. */
static MsmSignals_t signals = {
    .request.low_power = true
};

void MsmOps_SetPowerMode(MsmPowerMode_t mode)
{
    switch (mode) {
    case MSM_POWER_MODE_LOW:
        current_power_mode = mode;
        /* TODO: request a safe shutdown sequence for laser/TEC and power rails.
         * Keep the management circuitry powered as required by the state.
         * Do not cut power before dependent shutdown operations finish. */
        break;
    case MSM_POWER_MODE_HIGH:
        current_power_mode = mode;
        /* TODO: request the required power rails and laser/TEC preparation.
         * Apply interlocks; high-power mode alone does not enable laser output. */
        break;
    default:
        break;
    }
    /* TODO: completion signals must become true only after all required
     * hardware actions have actually finished. */
}

MsmPowerMode_t MsmOps_GetPowerMode(void)
{
    return current_power_mode;
}

/* ==================== Formal MSM Inputs ==================== */
void MsmOps_SignalSoftwareReset(bool asserted)
{
    signals.request.reset = asserted;
}

void MsmOps_SignalLowPowerRequest(bool asserted)
{
    signals.request.low_power = asserted;
}

void MsmOps_SignalSafetyFault(bool active)
{
    signals.fault_active = active;
}

bool MsmOps_GetSoftwareResetRequest(void)
{
    return signals.request.reset;
}

bool MsmOps_GetLowPowerRequest(void)
{
    return signals.request.low_power;
}

bool MsmOps_GetSafetyFault(void)
{
    return signals.fault_active;
}

void MsmOps_ReadSignals(const MsmCore_t *msm, MsmSignals_t *signals_in)
{
    (void)msm;
    if (signals_in == NULL) {
        return;
    }
    /* Fault publication is combined by MsmTask with Safety's fault latch.
     * Completion values are synchronous for the current framework. Replace
     * them with actual hardware completion checks when operations become async. */
    *signals_in = signals;
    signals_in->completion = completion;
}

/* ==================== State Actions ==================== */
static void MsmOps_StartReset(void)
{
    completion.reset = false;
    MsmOps_SetPowerMode(MSM_POWER_MODE_LOW);
    /* TODO: Reset management and module electronics. */
    completion.reset = true;
}

static void MsmOps_HoldReset(void)
{
    MsmOps_SetPowerMode(MSM_POWER_MODE_LOW);
    /* TODO: Maintain reset until ResetS is deasserted. */
}

static void MsmOps_StartManagementInit(void)
{
    completion.mgmt_init = false;
    MsmOps_SetPowerMode(MSM_POWER_MODE_LOW);
    /* TODO: Initialize management access and CMIS defaults. */
    completion.mgmt_init = true;
}

static void MsmOps_MaintainLowPower(void)
{
    MsmOps_SetPowerMode(MSM_POWER_MODE_LOW);
    /* TODO: Maintain low power with management access available. */
}

static void MsmOps_StartPowerUp(void)
{
    completion.power_up = false;
    MsmOps_SetPowerMode(MSM_POWER_MODE_HIGH);
    /* TODO: Start required Laser/TEC preparation. */
    completion.power_up = true;
}

static void MsmOps_EnableNormalOperation(void)
{
    MsmOps_SetPowerMode(MSM_POWER_MODE_HIGH);
    /* TODO: Allow normal commands subject to fault and safety permissions. */
}

static void MsmOps_StartPowerDown(void)
{
    completion.power_down = false;
    MsmOps_SetPowerMode(MSM_POWER_MODE_LOW);
    /* TODO: Confirm actual low power. */
    completion.power_down = true;
}

static void MsmOps_HandleFault(void)
{
    MsmOps_SetPowerMode(MSM_POWER_MODE_LOW);
    /* TODO: Latch fault, inhibit enable commands and request safe shutdown.
     * SafetyTask/hardware must enforce protection independently. */
}

/* ==================== State Hooks ==================== */
void MsmOps_Enter(void *user, MsmState_t state)
{
    (void)user;
    switch (state) {
    case MSM_RESETTING:
        MsmOps_StartReset();
        break;
    case MSM_RESET:
        MsmOps_HoldReset();
        break;
    case MSM_MGMT_INIT:
        MsmOps_StartManagementInit();
        break;
    case MSM_MODULE_LOW_PWR:
        MsmOps_MaintainLowPower();
        break;
    case MSM_MODULE_PWR_UP:
        MsmOps_StartPowerUp();
        break;
    case MSM_MODULE_READY:
        MsmOps_EnableNormalOperation();
        break;
    case MSM_MODULE_PWR_DN:
        MsmOps_StartPowerDown();
        break;
    case MSM_MODULE_FAULT:
        MsmOps_HandleFault();
        break;
    default:
        break;
    }
}

void MsmOps_Exit(void *user, MsmState_t state)
{
    (void)user;
    switch (state) {
    case MSM_RESETTING: completion.reset = false; break;
    case MSM_MGMT_INIT: completion.mgmt_init = false; break;
    case MSM_MODULE_PWR_UP: completion.power_up = false; break;
    case MSM_MODULE_PWR_DN: completion.power_down = false; break;
    default: break;
    }
    /* TODO: cancel pending operations when state actions become asynchronous. */
}
