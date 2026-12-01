#include "msm_ops.h"

void MsmOps_SetPowerMode(MsmPowerMode_t mode)
{
    switch (mode) {
    case MSM_POWER_MODE_LOW:
        /* TODO: request a safe shutdown sequence for laser/TEC and power rails.
         * Keep the management circuitry powered as required by the state.
         * Do not cut power before dependent shutdown operations finish. */
        break;
    case MSM_POWER_MODE_HIGH:
        /* TODO: request the required power rails and laser/TEC preparation.
         * Apply interlocks; high-power mode alone does not enable laser output. */
        break;
    default:
        break;
    }
    /* TODO: ReadSignals must report
     * completion only after all required state actions have actually finished.
     * This stub does not change shared power status or signal operation_done. */
}


void MsmOps_ReadSignals(const MsmCore_t *msm, MsmSignals_t *signals_in)
{
    (void)msm;
    /* TODO: snapshot ResetS/FaultS/LowPwrS/LowPwrExS from their owners.
     * Do not set operation_done merely because a command was queued.
     * Defaults intentionally keep the unfinished framework in Resetting. */
    *signals_in = (MsmSignals_t){ .low_power = true };
}

/* ==================== State Actions ==================== */
static void MsmOps_StartReset(void)
{
    MsmOps_SetPowerMode(MSM_POWER_MODE_LOW);
    /* TODO: Reset management and module electronics; report completion. */
}

static void MsmOps_HoldReset(void)
{
    MsmOps_SetPowerMode(MSM_POWER_MODE_LOW);
    /* TODO: Maintain reset until ResetS is deasserted. */
}

static void MsmOps_StartManagementInit(void)
{
    MsmOps_SetPowerMode(MSM_POWER_MODE_LOW);
    /* TODO: Initialize management access and CMIS defaults; report completion. */
}

static void MsmOps_MaintainLowPower(void)
{
    MsmOps_SetPowerMode(MSM_POWER_MODE_LOW);
    /* TODO: Maintain low power with management access available. */
}

static void MsmOps_StartPowerUp(void)
{
    MsmOps_SetPowerMode(MSM_POWER_MODE_HIGH);
    /* TODO: Start required Laser/TEC preparation; aggregate completion results. */
}

static void MsmOps_EnableNormalOperation(void)
{
    MsmOps_SetPowerMode(MSM_POWER_MODE_HIGH);
    /* TODO: Allow normal commands subject to fault and safety permissions. */
}

static void MsmOps_StartPowerDown(void)
{
    MsmOps_SetPowerMode(MSM_POWER_MODE_LOW);
    /* TODO: Confirm actual low power before reporting completion. */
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
    (void)state;
    /* TODO: cancel pending operations and clear their completion status. */
}
