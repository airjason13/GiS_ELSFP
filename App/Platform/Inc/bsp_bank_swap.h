/**
 * @file    bsp_bank_swap.h
 * @brief   STM32H533 Dual-Bank Flash Swap Controller Header
 * @note    Hardware Architecture Context:
 *          STM32H533RET6 contains 512KB Single/Dual-Bank embedded Flash (64 sectors @ 8KB/sector).
 *          Dual-Bank symmetrical configuration maps 256KB to physical Bank 1 (Sector 0~31)
 *          and 256KB to physical Bank 2 (Sector 32~63).
 *
 *          Hardware Bank Swap Mechanism:
 *          - Managed by FLASH_OPTSR_CUR Bit 31 (FLASH_OPTSR_SWAP_BANK).
 *          - When SWAP_BANK = 0:
 *              Physical Bank 1 is mapped to 0x0800_0000 (Active CPU execution space).
 *              Physical Bank 2 is mapped to 0x0804_0000 (Inactive / background update space).
 *          - When SWAP_BANK = 1:
 *              Physical Bank 2 is mapped to 0x0800_0000 (Active CPU execution space).
 *              Physical Bank 1 is mapped to 0x0804_0000 (Inactive / background update space).
 *
 *          Zero-PIC & Safe Rollback:
 *          The Linker Script always anchors the Vector Table and executable code at 0x0800_0000.
 *          Firmware images for both Bank 1 and Bank 2 are compiled with identical linker scripts
 *          without Position Independent Code (PIC) overhead.
 */

#ifndef BSP_BANK_SWAP_H
#define BSP_BANK_SWAP_H

#include "stm32h5xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  Queries which physical Flash Bank is currently mapped to 0x0800_0000 (Active Bank).
 * @return 1 if Physical Bank 1 is currently active (FLASH_OPTSR_SWAP_BANK == 0).
 *         2 if Physical Bank 2 is currently active (FLASH_OPTSR_SWAP_BANK == 1).
 */
uint32_t BSP_BankSwap_GetActiveBank(void);

/**
 * @brief  Queries which physical Flash Bank is currently mapped to 0x0804_0000 (Inactive Bank).
 * @return 2 if Bank 1 is active (target for background staging is Physical Bank 2).
 *         1 if Bank 2 is active (target for background staging is Physical Bank 1).
 */
uint32_t BSP_BankSwap_GetInactiveBank(void);

/**
 * @brief  Gets the base memory address of the inactive bank for background flashing/OTA.
 * @note   Regardless of which bank is currently active, the inactive bank is always accessed
 *         through the fixed alias window starting at 0x0804_0000.
 * @return 0x08040000UL
 */
uint32_t BSP_BankSwap_GetInactiveBaseAddress(void);

/**
 * @brief  Checks whether the hardware Bank Swap bit is currently asserted.
 * @return true if SWAP_BANK bit is 1 (Bank 2 active), false if SWAP_BANK is 0 (Bank 1 active).
 */
bool BSP_BankSwap_IsSwapped(void);

/**
 * @brief  Toggles the FLASH_OPTSR_SWAP_BANK option bit and performs hardware reload.
 * @note   Execution steps:
 *         1. Unlocks Flash and Option Bytes registers.
 *         2. Reads current Option Byte configuration.
 *         3. Inverts the SWAP_BANK bit (OB_SWAP_BANK_ENABLE <-> OB_SWAP_BANK_DISABLE).
 *         4. Writes the new value to FLASH_OPTSR_PRG.
 *         5. Calls HAL_FLASH_OB_Launch() which asserts OPTSTART.
 *         6. System automatically triggers Option Byte reload and resets the core.
 * @return HAL status code if error occurs before reload. Does not return if reload succeeds.
 */
HAL_StatusTypeDef BSP_BankSwap_ToggleAndReboot(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_BANK_SWAP_H */
