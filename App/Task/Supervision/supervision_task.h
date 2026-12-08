#ifndef APP_SUPERVISION_TASK_H
#define APP_SUPERVISION_TASK_H

#include "app_msg_types.h"
#include <stdint.h>

/* Initial engineering limits. Replace with the approved module limits. */
#define DDM_TEC_TEMP_WARNING_MDEGC       70000 //70°C
#define DDM_TEC_TEMP_ALARM_MDEGC         80000 //80°C
#define DDM_TEC_CURRENT_WARNING_MA        1200 //1200 mA
#define DDM_TEC_CURRENT_ALARM_MA          1500 //1500 mA
#define DDM_LASER_BIAS_WARNING_UA        80000 //80 mA
#define DDM_LASER_BIAS_ALARM_UA         100000 //100 mA
#define DDM_LASER_POWER_WARNING_UW        1000 //1000 µW
#define DDM_LASER_POWER_ALARM_UW           500 //500 µW

/* Alarm and warning maps use the same bit positions for each condition. */
#define DDM_BIT_TEC_TEMP                 (1UL << 0)
#define DDM_BIT_TEC_CURRENT              (1UL << 1)
#define DDM_BIT_LASER_BIAS(lane)         (1UL << (2U + (lane)))
#define DDM_BIT_LASER_POWER(lane)        (1UL << (2U + LASER_LANE_COUNT + (lane)))

/* Runs in the existing CubeMX-created task; does not return. */
void SupervisionTask_Run(void *argument);

#endif /* APP_SUPERVISION_TASK_H */
