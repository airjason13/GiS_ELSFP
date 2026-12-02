#include "platform_log.h"
#if PLATFORM_LOG_ENABLE && CMD_UART_TX_ENABLE
#include "cmsis_os2.h"
#include "stm32h5xx.h"
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>

static osMutexId_t log_mutex;

/******************************************************************************
* Function : PlatformLog_Init
* Arthur: Venom
* Purpose: Initialize platform logging mutex and disable stdout buffering for unbuffered UART output
* parameter: void -> int (0: success, -1: error)
* memo: None
**********************************************************************************/
int PlatformLog_Init(void)
{
    static const osMutexAttr_t attributes = {
        .name = "PlatformLog",
        .attr_bits = osMutexPrioInherit
    };

    /* Startup only: after osKernelInitialize, before osKernelStart. */
    if (osKernelGetState() != osKernelReady) {
        return -1;
    }
    if (log_mutex == NULL) {
        log_mutex = osMutexNew(&attributes);
        /* Disable stdout buffering so characters are flushed immediately to _write/UART 
         * without waiting for newline or internal buffer overflow. */
        setvbuf(stdout, NULL, _IONBF, 0);
    }
    return (log_mutex != NULL) ? 0 : -1;
}

/******************************************************************************
* Function : PlatformLog_Printf
* Arthur: Venom
* Purpose: Thread-safe formatted UART log output (mutex-protected when RTOS is running)
* parameter: const char *format, ... -> int (printed char count or -1 on error/ISR)
* memo: Allows pre-scheduler boot output; rejects ISR context
**********************************************************************************/
int PlatformLog_Printf(const char *format, ...)
{
    va_list args;
    int result;

    /* Never log from ISR context. */
    if ((format == NULL) || (__get_IPSR() != 0U)) {
        return -1;
    }

    const bool kernel_running = (osKernelGetState() == osKernelRunning);
    if (kernel_running) {
        if ((log_mutex == NULL) || (osMutexAcquire(log_mutex, osWaitForever) != osOK)) {
            return -1;
        }
    }

    va_start(args, format);
    result = vprintf(format, args);
    va_end(args);

    /* Keep buffered output within the same protected operation. */
    if (fflush(stdout) == EOF) {
        result = -1;
    }
    if (kernel_running && (osMutexRelease(log_mutex) != osOK)) {
        result = -1;
    }
    return result;
}

#else
/******************************************************************************
* Function : PlatformLog_Printf
* Arthur: Venom
* Purpose: Thread-safe formatted UART log output (mutex-protected when RTOS is running)
* parameter: const char *format, ... -> int (printed char count or -1 on error/ISR)
* memo: Allows pre-scheduler boot output; rejects ISR context
**********************************************************************************/
int PlatformLog_Printf(const char *format, ...)
{
    (void)format;
    return 0;
}

/******************************************************************************
* Function : PlatformLog_Init
* Arthur: Venom
* Purpose: Initialize platform logging mutex and disable stdout buffering for unbuffered UART output
* parameter: void -> int (0: success, -1: error)
* memo: None
**********************************************************************************/
int PlatformLog_Init(void)
{
    return 0; /* No logging mutex is needed when output is disabled. */
}
#endif /* PLATFORM_LOG_ENABLE */

int send_char(char ch)
{
    return debug_printf("%c", (unsigned char)ch);
}
