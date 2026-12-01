#include "msm_test.h"
#include <stddef.h>

#if MSM_TEST_INPUT_ENABLE
static bool test_reset, test_fault;
static bool test_low_power=true;
static bool test_done;
#endif

int32_t MsmTest_SetState(MsmCore_t *msm, uint32_t state)
{
#if MSM_TEST_INPUT_ENABLE
    if (msm==NULL || state>=MSM_STATE_COUNT) { return APP_RESULT_INVALID; }
    test_done=false;
    test_reset=state==MSM_RESET;
    test_fault=state==MSM_MODULE_FAULT;
    test_low_power=state!=MSM_MODULE_PWR_UP && state!=MSM_MODULE_READY;
    MsmCore_ChangeState(msm, (MsmState_t)state);
    return APP_RESULT_OK;
#else
    (void)msm; (void)state;
    return APP_RESULT_UNSUPPORTED;
#endif
}

int32_t MsmTest_SetSignal(const MsmCore_t *msm, uint16_t opcode, uint32_t value)
{
#if MSM_TEST_INPUT_ENABLE
    if (msm==NULL || value>1U) { return APP_RESULT_INVALID; }
    switch (opcode) {
    case APP_CMD_MSM_RESET: test_reset=value!=0U; break;
    case APP_CMD_MSM_LOWPOWER: test_low_power=value!=0U; break;
    case APP_CMD_MSM_FAULT: test_fault=value!=0U; break;
    case APP_CMD_MSM_DONE:
        if (value!=1U || (msm->state!=MSM_RESETTING && msm->state!=MSM_MGMT_INIT &&
            msm->state!=MSM_MODULE_PWR_UP && msm->state!=MSM_MODULE_PWR_DN)) {
            return APP_RESULT_INVALID;
        }
        test_done=true; 
		break;
    default: return APP_RESULT_UNSUPPORTED;
    }
    return APP_RESULT_OK;
#else
    (void)msm; (void)opcode; (void)value;
    return APP_RESULT_UNSUPPORTED;
#endif
}


void MsmTest_ApplySignals(MsmSignals_t *signals_in)
{
#if MSM_TEST_INPUT_ENABLE
    signals_in->reset=test_reset;
    signals_in->fault=test_fault;
    signals_in->low_power=test_low_power;
    signals_in->low_power_exit=test_low_power;
    signals_in->operation_done=test_done;
    test_done=false; /* Completion is a one-shot input. */
#else
    (void)signals_in;
#endif
}
