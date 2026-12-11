#include <hal/nrf_power.h>

namespace
{

void
WaitForNvmc()
{
    while (NRF_NVMC->READY == NVMC_READY_READY_Busy)
    {
    }
}

} // namespace

/*
 * Before the kernel and drivers. From the internal high-voltage regulator (VDDH), the GPIOs run
 * at the REGOUT0 voltage, which is 1.8 V after a full chip erase. Set 3.3 V as Espruino does.
 *
 * Zephyr's platform/hooks.h has no C linkage, so it's not included
 */
extern "C" void
board_early_init_hook()
{
    constexpr auto kVoutDefault = UICR_REGOUT0_VOUT_DEFAULT << UICR_REGOUT0_VOUT_Pos;
    constexpr auto kVout3V3 = UICR_REGOUT0_VOUT_3V3 << UICR_REGOUT0_VOUT_Pos;

    if (nrf_power_mainregstatus_get(NRF_POWER) != NRF_POWER_MAINREGSTATUS_HIGH ||
        (NRF_UICR->REGOUT0 & UICR_REGOUT0_VOUT_Msk) != kVoutDefault)
    {
        return;
    }

    NRF_NVMC->CONFIG = NVMC_CONFIG_WEN_Wen << NVMC_CONFIG_WEN_Pos;
    WaitForNvmc();

    const uint32_t regout0 = NRF_UICR->REGOUT0;
    NRF_UICR->REGOUT0 = (regout0 & ~UICR_REGOUT0_VOUT_Msk) | kVout3V3;
    WaitForNvmc();

    NRF_NVMC->CONFIG = NVMC_CONFIG_WEN_Ren << NVMC_CONFIG_WEN_Pos;
    WaitForNvmc();

    // Takes effect after a reset
    NVIC_SystemReset();
}
