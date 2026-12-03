#include "msm_test.h"
#include <stddef.h>

int32_t MsmTest_SetState(MsmCore_t *msm, uint32_t state)
{
#if MSM_TEST_INPUT_ENABLE
    if (msm==NULL || state>=MSM_STATE_COUNT) { return APP_RESULT_INVALID; }
    MsmCore_ChangeState(msm, (MsmState_t)state);
    return APP_RESULT_OK;
#else
    (void)msm; (void)state;
    return APP_RESULT_UNSUPPORTED;
#endif
}
