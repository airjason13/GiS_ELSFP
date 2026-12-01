#ifndef MSM_TASK_H
#define MSM_TASK_H
#include "app_msg_types.h"
#include "msm_core.h"
#include "task_ids.h"
#include <stdbool.h>
bool MsmTask_SetState(MsmState_t state, AppTaskId_t source, uint32_t id);
bool MsmTask_SetSignal(AppOpcode_t opcode, uint32_t value, AppTaskId_t source, uint32_t id);
/* Runs in the CubeMX-created MsmTask; does not return. */
void MsmTask_Run(void *argument);
#endif
