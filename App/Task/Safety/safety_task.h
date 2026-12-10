#ifndef APP_SAFETY_TASK_H
#define APP_SAFETY_TASK_H

/* Alarm-free duration required before Safety automatically clears its own
 * latched fault. Alarm returns restart the interval. */
#define SAFETY_FAULT_CLEAR_STABLE_MS 5000U

/* Runs in the existing CubeMX-created task; does not return. */
void SafetyTask_Run(void *argument);

#endif /* APP_SAFETY_TASK_H */
