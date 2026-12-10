#include "host_task.h"
#include "global_def.h"
#include "dispatcher.h"
#include "bsp_mode_switch.h"
#include "cmis_regmap.h"
#include "laser_task.h"
#include <stdio.h>

/******************************************************************************
* Function : HostMgmtTask_Run
* Arthur: Venom
* Purpose: Main execution loop for Host Management Task, handling CMIS telemetry and bus mode switch
* parameter: void *argument -> void
* memo: None
**********************************************************************************/
void HostMgmtTask_Run(void *argument)
{
    (void)argument;
    static AppTaskRuntime_t ctx;
    uint32_t pending = 0U;
    static uint32_t s_cmd_seq = 1U;
    static uint8_t s_last_txdis = 0xFF; /* Default power-on: all 8 channels disabled */

    for (;;) {
        /* 1. Process deferred bus mode handover requests (I3C <-> I2C) */
        bsp_mode_switch_process();

        pending |= ctx.events;
        pending &= ~(HOST_EVT_BUS_WRITE | HOST_EVT_MODE_SWITCH);

        /* 2. Reconcile Host Bus TxDisable mask (Page 02h Reg 0x82) level-triggered.
         * Safety first: disable requests are enqueued before enable requests, and
         * s_last_txdis is updated only when enqueue succeeds so failures retry. */
        {
            uint8_t current_txdis = cmis_regmap_get_txdis_mask();
            if (current_txdis != s_last_txdis) {
                uint8_t diff = current_txdis ^ s_last_txdis;
                uint8_t dis_mask = current_txdis & diff;
                uint8_t en_mask = (~current_txdis) & diff;

                if (dis_mask != 0U) {
                    if (LaserTask_SetEnable(dis_mask, false, APP_TASK_HOST, s_cmd_seq)) {
                        debug_printf("[HOST] Bus write: Disabling channels mask 0x%02X\r\n", dis_mask);
                        s_cmd_seq++;
                        s_last_txdis |= dis_mask;
                    }
                }
                if (en_mask != 0U) {
                    if (LaserTask_SetEnable(en_mask, true, APP_TASK_HOST, s_cmd_seq)) {
                        debug_printf("[HOST] Bus write: Enabling channels mask 0x%02X\r\n", en_mask);
                        s_cmd_seq++;
                        s_last_txdis &= (uint8_t)(~en_mask);
                    }
                }
            }
        }

        /* 3. Process inter-task request dispatcher and result mailboxes */
        Dispatcher_Process();

        /* 4. Read system shared snapshot and update CMIS 5.4 Shadow Memory */
        if (AppTask_ReadSnapshot(&ctx)) {
            /* Independent event notifications from sub-tasks */
            if ((pending & HOST_EVT_FAULT) != 0U) {
                debug_printf("[HOST] Safety sync: reported=%u fault=0x%08" PRIx32 "\r\n",
                    (unsigned)ctx.snapshot.fault.reported, ctx.snapshot.fault.latched_bits);
            }
            if ((pending & HOST_EVT_STATUS) != 0U) {
                debug_printf("[HOST] DDM sync: alarm=0x%08" PRIx32
                             " warning=0x%08" PRIx32 "\r\n",
                    ctx.snapshot.alarm.alarm_bits,
                    ctx.snapshot.alarm.warning_bits);
            }
            if ((pending & APP_EVT_MSM_STATE) != 0U) {
                debug_printf("[HOST] MSM sync: state=%" PRIu32 "\r\n",
                    ctx.snapshot.module.state);
            }

            /* --- Map SharedData into CMIS 5.4 Shadow Window --- */

            /* (A) Module temperature from the dedicated module sensor (0x0E-0x0F). */
            float temp_c = 25.0f;
            if ((ctx.snapshot.thermal.available_mask &
                 THERMAL_AVAILABLE_MODULE_TEMPERATURE) != 0U) {
                temp_c = (float)ctx.snapshot.thermal.module_temperature_mdegC / 1000.0f;
            }

            /* (B) Module Supply Voltage (0x10-0x11, nominal 3.3V) */
            float vcc_volts = 3.3f;

            /* (C) 8-Channel Optical Power & Laser Bias Telemetry (Page 10h) */
            uint16_t opt_power_0_1uW[LASER_LANE_COUNT] = {0};
            uint16_t bias_2uA[LASER_LANE_COUNT] = {0};
            uint8_t laser_active_mask = 0U;

            for (uint8_t ch = 0; ch < LASER_LANE_COUNT; ch++) {
                if (ctx.snapshot.laser[ch].actual.confirmed && ctx.snapshot.laser[ch].actual.enabled) {
                    laser_active_mask |= (1U << ch);
                }
                if (ctx.snapshot.laser[ch].measured.measurement_available) {
                    /* Optical power: SharedData is uW; CMIS 5.4 unit is 0.1 uW (multiply by 10) */
                    int32_t pwr = ctx.snapshot.laser[ch].measured.optical_power_uW * 10;
                    if (pwr < 0) pwr = 0;
                    if (pwr > 65535) pwr = 65535;
                    opt_power_0_1uW[ch] = (uint16_t)pwr;

                    /* Bias current: SharedData is uA; CMIS 5.4 unit is 2 uA (divide by 2) */
                    int32_t bias = ctx.snapshot.laser[ch].measured.bias_uA / 2;
                    if (bias < 0) bias = 0;
                    if (bias > 65535) bias = 65535;
                    bias_2uA[ch] = (uint16_t)bias;
                }
            }

            /* Push updated telemetry to Lower Page & Upper Page 10h */
            cmis_regmap_update_telemetry(temp_c, vcc_volts, opt_power_0_1uW, bias_2uA);

            /* Synchronize Lower Page 0x1A Laser Active Status Mask for Host Readback */
            cmis_regmap_set_laser_active_mask(laser_active_mask);

            /* Synchronize CMIS Module State in Lower Page Byte 3 */
            if (ctx.snapshot.fault.reported && ctx.snapshot.fault.latched_bits != 0U) {
                cmis_regmap_set_module_state(CMIS_MODULE_STATE_FAULT);
            } else if (ctx.snapshot.module.published) {
                if (laser_active_mask != 0U) {
                    cmis_regmap_set_module_state(CMIS_MODULE_STATE_READY);
                } else {
                    cmis_regmap_set_module_state(CMIS_MODULE_STATE_LOW_PWR);
                }
            }

            /* Synchronize Fault Flags in Lower Page Byte 8 */
            if (ctx.snapshot.fault.reported && ctx.snapshot.fault.latched_bits != 0U) {
                cmis_regmap_set_interrupt(CMIS_INT_FLAG_MODULE_FAULT, true);
            } else {
                cmis_regmap_set_interrupt(CMIS_INT_FLAG_MODULE_FAULT, false);
            }

            /* Synchronize Temperature Alarm Flag in Lower Page Byte 8 (Bit 2) */
            if (temp_c >= 50.0f || ctx.snapshot.alarm.alarm_bits != 0U) {
                cmis_regmap_set_interrupt(CMIS_INT_FLAG_TEMP_ALARM, true);
            } else {
                cmis_regmap_set_interrupt(CMIS_INT_FLAG_TEMP_ALARM, false);
            }
            pending = 0U;
        }

        AppTask_PublishStatus(&ctx, APP_TASK_HOST);

        /* Skip sleep if a bus handover request arrived during this iteration */
        if (bsp_mode_switch_has_pending()) {
            ctx.events = 0U;
            continue;
        }

        /* 50ms periodic sampling & event-driven wait */
        AppTask_WaitEvents(&ctx, HOST_EVT_ALL, 50U);
    }
}
