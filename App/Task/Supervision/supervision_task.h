#ifndef APP_SUPERVISION_TASK_H
#define APP_SUPERVISION_TASK_H

#include "app_msg_types.h"
#include <stdint.h>

/* Initial engineering limits. Replace with approved module limits. */
#define DDM_TEC_TEMP_WARNING_MDEGC       70000  /* 70.000 °C */
#define DDM_TEC_TEMP_ALARM_MDEGC         80000  /* 80.000 °C */
#define DDM_TEC_CURRENT_WARNING_MA        1200  /* 1200 mA */
#define DDM_TEC_CURRENT_ALARM_MA          1500  /* 1500 mA */
#define DDM_MODULE_TEMP_WARNING_MDEGC    70000  /* 70.000 °C */
#define DDM_MODULE_TEMP_ALARM_MDEGC      80000  /* 80.000 °C */
#define DDM_LASER_BIAS_WARNING_UA        80000  /* 80.000 mA */
#define DDM_LASER_BIAS_ALARM_UA         100000  /* 100.000 mA */
#define DDM_LASER_POWER_WARNING_UW        1000  /* 1000 µW */
#define DDM_LASER_POWER_ALARM_UW           500  /* 500 µW */

/* Alarm and warning maps use the same bit positions for each condition. */
typedef enum {
    DDM_ALARM_BIT_TEC1_TEMP = 0,
    DDM_ALARM_BIT_TEC2_TEMP = 1,
    DDM_ALARM_BIT_TEC1_CURRENT = 2,
    DDM_ALARM_BIT_TEC2_CURRENT = 3,
    DDM_ALARM_BIT_MODULE_TEMP = 4,
    DDM_ALARM_BIT_LASER1_BIAS = 5,
    DDM_ALARM_BIT_LASER2_BIAS,
    DDM_ALARM_BIT_LASER3_BIAS,
    DDM_ALARM_BIT_LASER4_BIAS,
    DDM_ALARM_BIT_LASER5_BIAS,
    DDM_ALARM_BIT_LASER6_BIAS,
    DDM_ALARM_BIT_LASER7_BIAS,
    DDM_ALARM_BIT_LASER8_BIAS,
    DDM_ALARM_BIT_LASER1_POWER,
    DDM_ALARM_BIT_LASER2_POWER,
    DDM_ALARM_BIT_LASER3_POWER,
    DDM_ALARM_BIT_LASER4_POWER,
    DDM_ALARM_BIT_LASER5_POWER,
    DDM_ALARM_BIT_LASER6_POWER,
    DDM_ALARM_BIT_LASER7_POWER,
    DDM_ALARM_BIT_LASER8_POWER
} DdmAlarmBit_t;

#define DDM_BIT_TEC_TEMP(index) \
    (1UL << (DDM_ALARM_BIT_TEC1_TEMP + (index)))
#define DDM_BIT_TEC_CURRENT(index) \
    (1UL << (DDM_ALARM_BIT_TEC1_CURRENT + (index)))
#define DDM_BIT_MODULE_TEMP \
    (1UL << DDM_ALARM_BIT_MODULE_TEMP)
#define DDM_BIT_LASER_BIAS(lane) \
    (1UL << (DDM_ALARM_BIT_LASER1_BIAS + (lane)))
#define DDM_BIT_LASER_POWER(lane) \
    (1UL << (DDM_ALARM_BIT_LASER1_POWER + (lane)))

/* Runs in the existing CubeMX-created task; does not return. */
void SupervisionTask_Run(void *argument);

#endif /* APP_SUPERVISION_TASK_H */
