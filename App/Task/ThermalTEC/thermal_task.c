#include "thermal_task.h"
#include "global_def.h"

/******************************************************************************
* Function : Tec_ReadTelemetry
* Arthur: Venom
* Purpose: Read TEC module temperature and current telemetry
* parameter: TecTelemetry_t *sample -> bool
* memo: None
**********************************************************************************/
static bool Tec_ReadTelemetry(TecTelemetry_t *sample)
{
    if (sample == NULL) return false;
    /* Simulated 25.0 C nominal module temperature and 350 mA TEC operating current */
    sample->temperature_mdegC = 25000;
    sample->current_mA = 350;
    sample->sample_tick = osKernelGetTickCount();
    sample->valid = true;
    return true;
}

void ThermalTask_Run(void *argument)
{
    (void)argument;
    static AppTaskRuntime_t ctx;
    for (;;) {
        if (AppTask_ReadSnapshot(&ctx)) {
            /* Observe module/fault snapshot here before real control actions.
             * TODO: implement hardware control and publish measured telemetry here. */
            TecTelemetry_t sample = {0};
            if (Tec_ReadTelemetry(&sample) && !SharedData_UpdateTec(&sample)) {
                ++ctx.status.failures;
            }
        }
        AppTask_PublishStatus(&ctx, APP_TASK_TEC);
        AppTask_WaitEvents(&ctx, APP_EVT_MODULE, 100U);
    }
}
