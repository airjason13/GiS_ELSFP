/**
  ******************************************************************************
  * @file    mock_thermal_task.c
  * @brief   Mock Thermal TEC Simulation Task with Thermodynamic Balance Model
  *          Provides link-time zero-intrusion replacement for production thermal_task.c
  ******************************************************************************
  */
#include "thermal_task.h"
#include "mock_sim.h"
#include "global_def.h"
#include "app_freertos.h"
#include <stdio.h>

/* Thermodynamic state in millidegrees Celsius and milliamperes */
static int32_t s_current_temp_mdegC = 32000; /* Power-on starts at ambient 32.0 C */
static int32_t s_tec_current_mA = 350;

/******************************************************************************
* Function : MockThermal_UpdatePhysics
* Arthur: Venom
* Purpose: Calculate thermodynamic heat balance, Peltier cooling and thermal coupling (integer math)
* parameter: TecTelemetry_t *sample -> void
* memo: Supports forced temperature injection for over-temperature alarm testing
**********************************************************************************/
static void MockThermal_UpdatePhysics(TecTelemetry_t *sample)
{
    uint32_t now = osKernelGetTickCount();
    int32_t forced_mdegC = MockSim_GetForcedTemp();

    if (forced_mdegC > 0) {
        /* Forced temperature injection mode: smooth approach towards forced temperature */
        int32_t temp_diff = forced_mdegC - s_current_temp_mdegC;
        s_current_temp_mdegC += temp_diff / 10;

        /* Simulated TEC controller tries to counter over-temperature */
        s_tec_current_mA = 350 + ((s_current_temp_mdegC - 25000) * 4) / 100;
        if (s_tec_current_mA < 100) s_tec_current_mA = 100;
        if (s_tec_current_mA > 1500) s_tec_current_mA = 1500;
    } else {
        /* Normal closed-loop thermodynamic simulation */
        const int32_t target_sp = 25000;   /* 25.0 C */
        const int32_t ambient_temp = 35000;/* 35.0 C */
        uint8_t active_lasers = MockSim_GetActiveLaserCount();

        /* Thermal load from active laser channels: ~60 mdegC per channel */
        int32_t laser_heat_mdegC = (int32_t)active_lasers * 60;

        /* Closed-loop TEC PID current driving */
        int32_t error = s_current_temp_mdegC - target_sp;
        s_tec_current_mA = 350 + (error * 45) / 1000 + (int32_t)active_lasers * 20;
        if (s_tec_current_mA < 150) s_tec_current_mA = 150;
        if (s_tec_current_mA > 1200) s_tec_current_mA = 1200;

        /* Net Peltier cooling effort vs ambient heat influx */
        int32_t cooling_mdegC = ((s_tec_current_mA - 150) * 16) / 100;
        int32_t heat_in_mdegC = ((ambient_temp - s_current_temp_mdegC) * 12) / 1000 + (laser_heat_mdegC * 15) / 100;

        s_current_temp_mdegC += (heat_in_mdegC - cooling_mdegC);
    }

    /* Small ADC measurement noise */
    int32_t temp_jitter = (int32_t)((now + 3U) % 7U) - 3;
    int32_t curr_jitter = (int32_t)((now + 11U) % 5U) - 2;

    sample->temperature_mdegC = s_current_temp_mdegC + temp_jitter;
    sample->current_mA = s_tec_current_mA + curr_jitter;
    sample->sample_tick = now;
    sample->valid = true;
}

/******************************************************************************
* Function : ThermalTask_Run
* Arthur: Venom
* Purpose: Main execution thread for Mock Thermal TEC Simulation Task
* parameter: void *argument -> void
* memo: Link-time replacement for production ThermalTask_Run
**********************************************************************************/
void ThermalTask_Run(void *argument)
{
    (void)argument;
    static AppTaskRuntime_t ctx;

    for (;;) {
        if (AppTask_ReadSnapshot(&ctx)) {
            TecTelemetry_t sample = {0};
            MockThermal_UpdatePhysics(&sample);

            if (!SharedData_UpdateTec(&sample)) {
                ++ctx.status.failures;
            }
        }

        AppTask_PublishStatus(&ctx, APP_TASK_TEC);

        /* 50ms periodic sampling */
        AppTask_WaitEvents(&ctx, APP_EVT_MODULE, 50U);
    }
}
