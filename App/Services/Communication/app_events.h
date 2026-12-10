#ifndef APP_EVENTS_H
#define APP_EVENTS_H
#include "task_ids.h"
#include "platform_event.h"
#include <stdbool.h>
#include <stdint.h>

/*
 * Event Bit Allocation (4-bit Nibble Functional Zones + enum auto-increment)
 * ---------------------------------------------------------------------------
 * Rationale:
 *   - Replaces error-prone manual (1UL << N) shifts so parallel edits cannot
 *     silently collide on the same bit.
 *   - Aligns each functional category to one Hex nibble (0x000F / 0x00F0 /
 *     0x0F00 / 0xF000) for instant log/SWD readability.
 *   - Enforces compile-time zone boundary and CMSIS-RTOS2 bit-31 reservation
 *     checks (bit 31 is reserved for osFlagsError).
 *   - Bit order does NOT imply execution priority; handling order is defined
 *     explicitly inside each task loop.
 */
typedef enum {
    /* 0x000F (bits 0..3): System broadcast & safety fault */
    MSM_EVT_BIT_STATE_CHANGED = 0,
    SAFETY_EVT_BIT_FAULT,
    DDM_EVT_BIT_ALARM,
    APP_EVT_BIT_SYS_END,

    /* 0x00F0 (bits 4..7): Queue wakeup doorbells (paired with app_msg.c) */
    HOST_EVT_BIT_CMD = 4,
    HOST_EVT_BIT_RESULT,
    MSM_EVT_BIT_INPUT,
    APP_EVT_BIT_COMMAND,
    APP_EVT_BIT_QUEUE_END,

    /* 0x0F00 (bits 8..11): External bus / hardware ISR notifications */
    HOST_EVT_BIT_BUS_WRITE = 8,
    HOST_EVT_BIT_MODE_SWITCH,
    APP_EVT_BIT_BUS_END,

    /* 0xF000 (bits 12..15): Reserved for future telemetry events */
    APP_EVT_BIT_TELEM_END = 12
} AppEventBit_t;

#if defined(__cplusplus)
#define APP_EVT_STATIC_ASSERT(cond, msg) static_assert((cond), msg)
#else
#define APP_EVT_STATIC_ASSERT(cond, msg) _Static_assert((cond), msg)
#endif

/* Compile-time zone boundary & CMSIS-RTOS2 31-bit limit guards */
APP_EVT_STATIC_ASSERT(APP_EVT_BIT_SYS_END   <= 4U,  "System event zone overflow (bits 0..3)");
APP_EVT_STATIC_ASSERT(APP_EVT_BIT_QUEUE_END <= 8U,  "Queue event zone overflow (bits 4..7)");
APP_EVT_STATIC_ASSERT(APP_EVT_BIT_BUS_END   <= 12U, "Bus event zone overflow (bits 8..11)");
APP_EVT_STATIC_ASSERT(APP_EVT_BIT_TELEM_END <= 16U, "Telemetry event zone overflow (bits 12..15)");
APP_EVT_STATIC_ASSERT(APP_EVT_BIT_TELEM_END <= 31U, "CMSIS-RTOS2 bit 31 is reserved for osFlagsError");

#define APP_EVT_FLAG(bit)    (1UL << (uint32_t)(bit))

/* Zone 0 (0x000F): System broadcast & safety */
#define MSM_EVT_CHANGED      APP_EVT_FLAG(MSM_EVT_BIT_STATE_CHANGED)  /* MSM -> subscribed tasks (broadcast) */
#define SAFETY_EVT_FAULT     APP_EVT_FLAG(SAFETY_EVT_BIT_FAULT)     /* Safety -> MSM */
#define DDM_EVT_ALARM        APP_EVT_FLAG(DDM_EVT_BIT_ALARM)        /* SupervisionDDM -> Safety */

/* Zone 1 (0x00F0): Queue wakeup doorbells */
#define HOST_EVT_CMD         APP_EVT_FLAG(HOST_EVT_BIT_CMD)         /* Command requester -> HostMgmt */
#define HOST_EVT_RESULT      APP_EVT_FLAG(HOST_EVT_BIT_RESULT)      /* Worker task -> HostMgmt */
#define MSM_EVT_INPUT        APP_EVT_FLAG(MSM_EVT_BIT_INPUT)        /* Command requester -> MSM */
#define APP_EVT_COMMAND      APP_EVT_FLAG(APP_EVT_BIT_COMMAND)      /* HostMgmt -> worker task */

/* Zone 2 (0x0F00): External I2C/I3C bus & handover */
#define HOST_EVT_BUS_WRITE   APP_EVT_FLAG(HOST_EVT_BIT_BUS_WRITE)   /* I2C/I3C ISR -> HostMgmt */
#define HOST_EVT_MODE_SWITCH APP_EVT_FLAG(HOST_EVT_BIT_MODE_SWITCH) /* Bus mode switch -> HostMgmt */

/* Composite event masks */
#define HOST_EVT_ALL (HOST_EVT_CMD | HOST_EVT_RESULT | MSM_EVT_CHANGED | HOST_EVT_BUS_WRITE | HOST_EVT_MODE_SWITCH) /* HostMgmt wait mask */
#define MSM_EVT_ALL  (MSM_EVT_CHANGED | MSM_EVT_INPUT | SAFETY_EVT_FAULT) /* MSM wait mask */

#define APP_TASK_BIT(id)     (1UL << (id))
#define APP_OTHER_TASKS(id)  (((1UL << APP_TASK_COUNT) - 1UL) & ~APP_TASK_BIT(id))

/******************************************************************************
* Function : AppEvents_Notify
* Arthur: Venom
* Purpose: Set one or more thread event flags on a target application task
* parameter: AppTaskId_t target, uint32_t flags -> bool
* memo: ISR-safe when scheduler has started (osKernelRunning / osKernelLocked)
**********************************************************************************/
bool AppEvents_Notify(AppTaskId_t target, uint32_t flags);
/* True only when called by the specified application task. */
bool AppEvents_IsCurrentTask(AppTaskId_t task);

/******************************************************************************
* Function : AppEvents_NotifyTargets
* Arthur: Venom
* Purpose: Broadcast event flags to multiple tasks specified by target bitmask
* parameter: uint32_t targets, uint32_t flags -> uint32_t (bitmask of failed targets)
* memo: Non-atomic per-target notify; caller may retry returned failed bits
**********************************************************************************/
uint32_t AppEvents_NotifyTargets(uint32_t targets, uint32_t flags);
#endif
