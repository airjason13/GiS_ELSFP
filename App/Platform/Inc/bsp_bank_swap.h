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

/******************************************************************************
* Function : BSP_BankSwap_GetActiveBank
* Arthur: Venom
* Purpose: Queries which physical Flash Bank is currently mapped to 0x0800_0000 (Active Bank)
* parameter: void -> uint32_t (1: Physical Bank 1 active, 2: Physical Bank 2 active)
* memo: None
**********************************************************************************/
uint32_t BSP_BankSwap_GetActiveBank(void);

/******************************************************************************
* Function : BSP_BankSwap_GetInactiveBank
* Arthur: Venom
* Purpose: Queries which physical Flash Bank is currently mapped to 0x0804_0000 (Inactive Bank)
* parameter: void -> uint32_t (1: Physical Bank 1 inactive, 2: Physical Bank 2 inactive)
* memo: None
**********************************************************************************/
uint32_t BSP_BankSwap_GetInactiveBank(void);

/******************************************************************************
* Function : BSP_BankSwap_GetInactiveBaseAddress
* Arthur: Venom
* Purpose: Gets the base memory address of the inactive bank for background flashing/OTA
* parameter: void -> uint32_t (0x08040000UL)
* memo: None
**********************************************************************************/
uint32_t BSP_BankSwap_GetInactiveBaseAddress(void);

/******************************************************************************
* Function : BSP_BankSwap_IsSwapped
* Arthur: Venom
* Purpose: Checks whether the hardware Bank Swap bit is currently asserted
* parameter: void -> bool (true: Bank 2 active, false: Bank 1 active)
* memo: None
**********************************************************************************/
bool BSP_BankSwap_IsSwapped(void);

/******************************************************************************
* Function : BSP_BankSwap_ToggleAndReboot
* Arthur: Venom
* Purpose: Toggles the FLASH_OPTSR_SWAP_BANK option bit and performs hardware reload to reboot
* parameter: void -> HAL_StatusTypeDef (returns HAL status if error before reboot)
* memo: None
**********************************************************************************/
HAL_StatusTypeDef BSP_BankSwap_ToggleAndReboot(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_BANK_SWAP_H */
