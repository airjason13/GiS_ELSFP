#include "msm_test.h"
#include <stddef.h>

#if MSM_TEST_INPUT_ENABLE
static bool test_reset_requested;
static bool test_fault_active;
static bool test_low_power_requested=true;
#endif

int32_t MsmTest_SetState(MsmCore_t *msm, uint32_t state)
{
#if MSM_TEST_INPUT_ENABLE
    if (msm==NULL || state>=MSM_STATE_COUNT) { return APP_RESULT_INVALID; }
    test_reset_requested=state==MSM_RESET;
    test_fault_active=state==MSM_MODULE_FAULT;
    test_low_power_requested=state!=MSM_MODULE_PWR_UP && state!=MSM_MODULE_READY;
    MsmCore_ChangeState(msm, (MsmState_t)state);
    return APP_RESULT_OK;
#else
    (void)msm; (void)state;
    return APP_RESULT_UNSUPPORTED;
#endif
}

int32_t MsmTest_SetSignal(MsmTestSignal_t signal,
                          bool active)
{
#if MSM_TEST_INPUT_ENABLE
    switch (signal) {
    case MSM_TEST_SIGNAL_RESET_REQUESTED:
        test_reset_requested=active;
        break;
    case MSM_TEST_SIGNAL_LOW_POWER_REQUESTED:
        test_low_power_requested=active;
        break;
    case MSM_TEST_SIGNAL_FAULT_ACTIVE:
        test_fault_active=active;
        break;
    default: return APP_RESULT_UNSUPPORTED;
    }
    return APP_RESULT_OK;
#else
    (void)signal; (void)active;
    return APP_RESULT_UNSUPPORTED;
#endif
}


void MsmTest_ApplySignals(MsmSignals_t *signals_in)
{
#if MSM_TEST_INPUT_ENABLE
    signals_in->request.reset=test_reset_requested;
    signals_in->fault_active=test_fault_active;
    signals_in->request.low_power=test_low_power_requested;
    signals_in->request.power_down=test_low_power_requested;
#else
    (void)signals_in;
#endif
}
