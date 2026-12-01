#ifndef MSM_TEST_H
#define MSM_TEST_H
#include "msm_core.h"
#include "app_msg_types.h"

/* Software test signals only; disable when real hardware operations are integrated. */
#ifndef MSM_TEST_INPUT_ENABLE
#define MSM_TEST_INPUT_ENABLE 1
#endif
/* Single owner: MsmTask. Direct selection invokes exit/enter operations. */
int32_t MsmTest_SetState(MsmCore_t *msm, uint32_t state);
int32_t MsmTest_SetSignal(const MsmCore_t *msm, uint16_t opcode, uint32_t value);
void MsmTest_ApplySignals(MsmSignals_t *signals_in);
#endif
