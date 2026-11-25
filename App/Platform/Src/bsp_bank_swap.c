/**
 * @file    bsp_bank_swap.c
 * @brief   STM32H533 Dual-Bank Flash Swap Controller Implementation
 * @note    [GiS Dual-Bank Architecture]:
 *          This module encapsulates Option Byte reading, bit manipulation, and Option Byte
 *          Launch reload for seamless, bootloader-less bank swapping on STM32H533RET6.
 *
 *          Safety & Robustness Guarantees:
 *          1. Interrupt Disabling: Critical Option Byte modification and OPTSTART launch are
 *             performed under __disable_irq() to prevent preemption or RTOS task switching.
 *          2. Targeted Mask Modification: Uses MODIFY_REG via HAL_FLASHEx_OBProgram() with mask
 *             FLASH_OPTSR_SWAP_BANK, ensuring other user options (BOR, WDT, TZEN) are preserved.
 *          3. Safe Reset Fallback: If HAL_FLASH_OB_Launch() completes without hardware reset,
 *             an immediate NVIC_SystemReset() is executed.
 */

#include "bsp_bank_swap.h"
#include "platform_log.h"
#include <stdio.h>

/******************************************************************************
* Function : BSP_BankSwap_GetActiveBank
* Arthur: Venom
* Purpose: Queries which physical Flash Bank is currently mapped to 0x0800_0000 (Active Bank)
* parameter: void -> uint32_t (1: Physical Bank 1 active, 2: Physical Bank 2 active)
* memo: None
**********************************************************************************/
uint32_t BSP_BankSwap_GetActiveBank(void)
{
    /* Bit 31 of FLASH_OPTSR_CUR determines which physical bank is mapped to 0x0800_0000:
     * 0 = Physical Bank 1 is Active
     * 1 = Physical Bank 2 is Active */
    return (FLASH->OPTSR_CUR & FLASH_OPTSR_SWAP_BANK) ? 2U : 1U;
}

/******************************************************************************
* Function : BSP_BankSwap_GetInactiveBank
* Arthur: Venom
* Purpose: Queries which physical Flash Bank is currently mapped to 0x0804_0000 (Inactive Bank)
* parameter: void -> uint32_t (1: Physical Bank 1 inactive, 2: Physical Bank 2 inactive)
* memo: None
**********************************************************************************/
uint32_t BSP_BankSwap_GetInactiveBank(void)
{
    /* Returns the physical bank mapped to 0x0804_0000 for staging updates */
    return (FLASH->OPTSR_CUR & FLASH_OPTSR_SWAP_BANK) ? 1U : 2U;
}

/******************************************************************************
* Function : BSP_BankSwap_GetInactiveBaseAddress
* Arthur: Venom
* Purpose: Gets the base memory address of the inactive bank for background flashing/OTA
* parameter: void -> uint32_t (0x08040000UL)
* memo: None
**********************************************************************************/
uint32_t BSP_BankSwap_GetInactiveBaseAddress(void)
{
    /* The inactive bank is always mapped at 0x0804_0000 regardless of active bank */
    return 0x08040000UL;
}

/******************************************************************************
* Function : BSP_BankSwap_IsSwapped
* Arthur: Venom
* Purpose: Checks whether the hardware Bank Swap bit is currently asserted
* parameter: void -> bool (true: Bank 2 active, false: Bank 1 active)
* memo: None
**********************************************************************************/
bool BSP_BankSwap_IsSwapped(void)
{
    return (FLASH->OPTSR_CUR & FLASH_OPTSR_SWAP_BANK) != 0U;
}

/******************************************************************************
* Function : BSP_BankSwap_ToggleAndReboot
* Arthur: Venom
* Purpose: Toggles the FLASH_OPTSR_SWAP_BANK option bit and performs hardware reload to reboot
* parameter: void -> HAL_StatusTypeDef (returns HAL status if error before reboot)
* memo: None
**********************************************************************************/
HAL_StatusTypeDef BSP_BankSwap_ToggleAndReboot(void)
{
    FLASH_OBProgramInitTypeDef OBInit;
    HAL_StatusTypeDef status;

    /* Inform system before entering critical section */
    debug_printf("[BANK] Initiating Option Byte Flash Bank Swap...\r\n");
    debug_printf("[BANK] Current Active: Bank %lu -> Next Active: Bank %lu\r\n",
                 (unsigned long)BSP_BankSwap_GetActiveBank(),
                 (unsigned long)BSP_BankSwap_GetInactiveBank());

    /* Disable interrupts to prevent RTOS scheduler intervention during Flash write */
    __disable_irq();

    /* Step 1: Unlock Flash Interface */
    status = HAL_FLASH_Unlock();
    if (status != HAL_OK) {
        __enable_irq();
        return status;
    }

    /* Step 2: Unlock Option Bytes control registers */
    status = HAL_FLASH_OB_Unlock();
    if (status != HAL_OK) {
        (void)HAL_FLASH_Lock();
        __enable_irq();
        return status;
    }

    /* Step 3: Retrieve current Option Byte settings */
    HAL_FLASHEx_OBGetConfig(&OBInit);

    /* Step 4: Configure User Option Byte to toggle SWAP_BANK bit */
    OBInit.OptionType = OPTIONBYTE_USER;
    OBInit.USERType   = OB_USER_SWAP_BANK;

    if ((FLASH->OPTSR_CUR & FLASH_OPTSR_SWAP_BANK) != 0U) {
        /* Currently Bank 2 is active -> Flip back to Bank 1 active */
        OBInit.USERConfig = OB_SWAP_BANK_DISABLE;
    } else {
        /* Currently Bank 1 is active -> Flip to Bank 2 active */
        OBInit.USERConfig = OB_SWAP_BANK_ENABLE;
    }

    /* Step 5: Program modified SWAP_BANK bit into FLASH_OPTSR_PRG */
    status = HAL_FLASHEx_OBProgram(&OBInit);
    if (status != HAL_OK) {
        (void)HAL_FLASH_OB_Lock();
        (void)HAL_FLASH_Lock();
        __enable_irq();
        return status;
    }

    /* Step 6: Launch Option Byte reload (asserts OPTSTART bit)
     * This instructs the Flash memory controller to commit the option bytes
     * and automatically trigger a hardware system reset with the new bank mapping. */
    status = HAL_FLASH_OB_Launch();

    /* Fallback: in case OB_Launch returns without immediate system reset */
    NVIC_SystemReset();

    return status;
}
