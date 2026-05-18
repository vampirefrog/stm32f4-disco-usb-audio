/* Minimal SystemInit -- the real clock tree is set up in SystemClock_Config()
 * from main.c. We just enable the FPU and reset RCC to a known state.
 *
 * SystemCoreClock is updated after main calls HAL_RCC_GetHCLKFreq via
 * SystemCoreClockUpdate() (provided by HAL through CMSIS); we just declare
 * the symbol here at the conservative HSI default.
 */

#include "stm32f4xx.h"

uint32_t SystemCoreClock = 16000000U;

const uint8_t  AHBPrescTable[16] = {0,0,0,0,0,0,0,0,1,2,3,4,6,7,8,9};
const uint8_t  APBPrescTable[8]  = {0,0,0,0,1,2,3,4};

void SystemInit(void)
{
#if (__FPU_PRESENT == 1) && (__FPU_USED == 1)
    SCB->CPACR |= ((3UL << 10*2) | (3UL << 11*2));   /* CP10/CP11 full access */
#endif

    RCC->CR |= 0x00000001U;          /* HSION */
    RCC->CFGR  = 0x00000000U;
    RCC->CR   &= 0xFEF6FFFFU;        /* HSEON, CSSON, PLLON off */
    RCC->PLLCFGR = 0x24003010U;      /* reset value */
    RCC->CR   &= 0xFFFBFFFFU;        /* HSEBYP off */
    RCC->CIR   = 0x00000000U;        /* mask all RCC interrupts */

    SCB->VTOR = FLASH_BASE;          /* vector table at start of flash */
}

void SystemCoreClockUpdate(void)
{
    /* Recompute SystemCoreClock from RCC registers. */
    uint32_t sysclk = 16000000U;
    uint32_t pllm, pllvco, pllp, pllsource;

    switch (RCC->CFGR & RCC_CFGR_SWS) {
    case RCC_CFGR_SWS_HSI: sysclk = HSI_VALUE; break;
    case RCC_CFGR_SWS_HSE: sysclk = HSE_VALUE; break;
    case RCC_CFGR_SWS_PLL:
        pllsource = (RCC->PLLCFGR & RCC_PLLCFGR_PLLSRC) >> 22;
        pllm = RCC->PLLCFGR & RCC_PLLCFGR_PLLM;
        pllvco = ((pllsource ? HSE_VALUE : HSI_VALUE) / pllm) *
                 ((RCC->PLLCFGR & RCC_PLLCFGR_PLLN) >> 6);
        pllp = ((((RCC->PLLCFGR & RCC_PLLCFGR_PLLP) >> 16) + 1U) * 2U);
        sysclk = pllvco / pllp;
        break;
    default: break;
    }

    sysclk >>= AHBPrescTable[(RCC->CFGR & RCC_CFGR_HPRE) >> 4];
    SystemCoreClock = sysclk;
}
