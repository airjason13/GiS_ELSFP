#include "msm_cmd.h"
#include "cmd_request.h"
#include "msm_core.h"
#include "msm_task.h"
#include "msm_ops.h"
#include "platform_log.h"
#include "shared_data.h"
#include <inttypes.h>
#include <string.h>

static bool ReadMsmSnapshot(SharedSnapshot_t *snapshot)
{
    if (SharedData_GetSnapshot(snapshot)) { return true; }
    debug_printf("[CMD] shared data unavailable\r\n");
    return false;
}

static void PrintMsmStatus(const SharedSnapshot_t *snapshot)
{
    if (!snapshot->module.published) {
        debug_printf("[CMD] module: not published\r\n");
        return;
    }
    debug_printf("[CMD] MSM=%s seq=%" PRIu32 " power=%u\r\n",
                 MsmCore_StateName((MsmState_t)snapshot->module.state),
                 snapshot->module.broadcast_sequence, (unsigned)snapshot->module.power);
}

void Cmd_GetMsmStatus(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;

    SharedSnapshot_t snapshot;
    if (ReadMsmSnapshot(&snapshot)) { PrintMsmStatus(&snapshot); }
}

void Cmd_GetMsmReset(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    debug_printf("[CMD] MSM reset=%u\r\n", MsmOps_GetSoftwareResetRequest() ? 1U : 0U);
}

void Cmd_GetMsmLowPower(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    debug_printf("[CMD] MSM lowpower=%u\r\n", MsmOps_GetLowPowerRequest() ? 1U : 0U);
}

void Cmd_GetMsmFault(unsigned argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    debug_printf("[CMD] MSM fault=%u\r\n", MsmOps_GetSafetyFault() ? 1U : 0U);
}

typedef struct {
    AppOpcode_t opcode;
    uint32_t value;
} MsmSetting_t;

/* Module adapter: submit through the MSM API, without receiving results. */
static bool SendMsmSetting(AppTaskId_t source, uint32_t id, const void *context)
{
    const MsmSetting_t *setting=context;
    return MsmTask_SetSignal(setting->opcode,setting->value,source,id);
}

static void SubmitSignal(AppOpcode_t opcode, const char *text)
{
    if (strcmp(text,"0")!=0 && strcmp(text,"1")!=0) {
        debug_printf("[CMD] invalid MSM value\r\n");
        return;
    }
    const MsmSetting_t setting={.opcode=opcode,.value=(uint32_t)(text[0]-'0')};
    debug_printf("[CMD] MSM signal request; hardware completion is simulated\r\n");
    (void)CmdRequest_Send(opcode,SendMsmSetting,&setting);
}

void Cmd_SetMsmReset(unsigned argc, char *const argv[])
{
    (void)argc;
    SubmitSignal(APP_CMD_MSM_RESET,argv[0]);
}

void Cmd_SetMsmLowPower(unsigned argc, char *const argv[])
{
    (void)argc;
    SubmitSignal(APP_CMD_MSM_LOWPOWER,argv[0]);
}

void Cmd_SetMsmFault(unsigned argc, char *const argv[])
{
    (void)argc;
    SubmitSignal(APP_CMD_MSM_FAULT,argv[0]);
}

static bool SendMsmState(AppTaskId_t source, uint32_t id, const void *context)
{
    return MsmTask_SetState(*(const MsmState_t *)context,source,id);
}

void Cmd_SetMsmState(unsigned argc, char *const argv[])
{
    (void)argc;
    /* Current state IDs are single decimal digits. */
    if (argv[0][0]<'0' || argv[0][0]>'9' || argv[0][1]!='\0' ||
        (unsigned)(argv[0][0]-'0')>=MSM_STATE_COUNT) {
        debug_printf("[CMD] invalid MSM state: use 0..%u\r\n",(unsigned)MSM_STATE_COUNT-1U);
        return;
    }
    const MsmState_t state=(MsmState_t)(argv[0][0]-'0');
    debug_printf("[CMD] MSM test state: %s (%u)\r\n",MsmCore_StateName(state),(unsigned)state);
    (void)CmdRequest_Send(APP_CMD_MSM_SET_STATE,SendMsmState,&state);
}
