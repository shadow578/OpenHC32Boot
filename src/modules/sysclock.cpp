#include "sysclock.h"
#include "../config.h"
#include "log.h"

#include <hc32_ddl.h>

#if APP_PRECONFIGURE_SYSTEM_CLOCK == 1
#if SKIP_CLOCK_RESTORE != 1
#error "APP_PRECONFIGURE_SYSTEM_CLOCK requires SKIP_CLOCK_RESTORE to be 1."
#endif
#endif

namespace sysclock
{
  namespace internal // Helpers *heavily* based on HC32 Arduino core's sysclock_util.h
  {
    /**
     * @brief init external XTAL clock source
     */
    inline void configure_xtal()
    {
      // configure and enable XTAL clock source
      stc_clk_xtal_cfg_t xtalConf = {
          .enFastStartup = Enable,
          .enMode = ClkXtalModeOsc,
          .enDrv = ClkXtalLowDrv,
      };
      CLK_XtalConfig(&xtalConf);
      CLK_XtalCmd(Enable);
    }

    /**
     * @brief init main PLL (MPLL), with XTAL as source
     * @param pllSource PLL source (XTAL or HRC)
     * @param pllConfig PLL configuration. see notes below.
     *
     * @note
     * the HC32F460 has two PLLs, MPLL and UPLL, each with 3 "channels" (P,Q,R).
     *
     * the PLLs can be clock sources for different units:
     * - MPLL
     *   - P: sysclock (additional dividers for HCLK, PCLKn, ...)
     *   - Q: ADC (PCLK2, PCLK4), USB (UCLK), I2Sn (I2SnCLK)
     *   - R: "
     * - UPLL
     *   - P: ADC (PCLK2, PCLK4), USB (UCLK), I2Sn (I2SnCLK)
     *   - Q: "
     *   - R: "
     * (refer to HC32F460 user manual, Section 4.2.1, Figure 4-1)
     *
     * PLLs can be sourced from either XTAL or HRC (internal high-speed RC clock)
     *
     * PLL output clock is calculated as ((clock_source / M) * N) / [P|Q|R].
     * - M is pre-divider
     * - N is pre-multiplier
     * - [P|Q|R] is channel divider
     *
     * XTAL can be between 4 and 25 MHz, default is 8 MHz (if using a different XTAL, set XTAL_VALUE)
     */
    inline void configure_mpll(
        en_clk_pll_source_t pllSource,
        const stc_clk_mpll_cfg_t *pllConfig)
    {
      // configure PLL
      CLK_SetPllSource(pllSource);
      CLK_MpllConfig(pllConfig);

      // enable MPLL and wait until ready
      CLK_MpllCmd(Enable);
      while (CLK_GetFlagStatus(ClkFlagMPLLRdy) != Set)
        ;
    }

    /**
     * @brief setup flash wait cycles and cache to safe values for HCLK <= 200 MHz
     *
     * @note
     * this function sets safe values for HCLK = 200 MHz, but should be safe to use for lower clocks as well
     *
     * @note
     * refer to HC32F460 user manual, Section 7.4, Table 7-1 for values to use
     *
     * @note set flash wait cycles before switching sysclk
     */
    inline void configure_flash_wait_cycles()
    {
      EFM_Unlock();

      // ultra-low-power mode only supported for HCLK <= 2 MHz
      EFM_SetReadMode(NormalRead);

      // 168 < HCLK <= 200 MHz, 5 wait cycles are required
      EFM_SetLatency(EFM_LATENCY_5);

      // enable instruction cache
      EFM_InstructionCacheCmd(Enable);
      EFM_Lock();
    }

    /**
     * @brief setup SRAM wait cycles
     * @param readWaitCycles number of wait cycles for read access. default is safe for up to 200 MHz HCLK
     * @param writeWaitCycles number of wait cycles for write access. default is safe for up to 200 MHz HCLK
     *
     * @note
     * at higher clocks, the SRAM wait cycles must be configured
     * - 0 < HCLK <= 100 MHz, 0 wait cycles are valid
     * - 0 < HCLK <= 200 MHz, min. 1 wait cycle is required
     *
     * (refer to HC32F460 user manual, Section 8.1, Table 8-1)
     *
     * @note this function also configures ECC and parity to reset on any error
     *
     * @note set SRAM wait cycles before switching sysclk
     */
    inline void configure_sram_wait_cycles(
        en_sram_rw_cycle_t readWaitCycles = SramCycle2,
        en_sram_rw_cycle_t writeWaitCycles = SramCycle2)
    {
      stc_sram_config_t config = {
          // all SRAM units
          .u8SramIdx = Sram12Idx | Sram3Idx | SramHsIdx | SramRetIdx,

          // read/write wait cycles
          .enSramRC = readWaitCycles,
          .enSramWC = writeWaitCycles,

          // ECC and parity configuration
          // (use ECC and parity, reset on any error)
          .enSramEccMode = EccMode3,
          .enSramEccOp = SramReset,
          .enSramPyOp = SramReset,
      };
      SRAM_Init(&config);
    }

  } // namespace internal

  void _apply(const bool restore)
  {
    // when setting the clock configuration:
    // setup EXCLK clock according to HC32F460 Reference Manual, Section 4.4 "Working Clock Specification", Note 2:
    // "HCLK frequency: EXCLK frequency = 2:1, 4:1, 8:1, 16:1, 32:1"
    // PCLKx are also set up according to the same section, with 1:1 ratio.
    //
    // when restoring the clock configuration:
    // set all clocks to 1:1 ratio, according to Section 4.11.21 "CMU Clock Divider Configuration Register (CMU_SCFGR)"
    stc_clk_sysclk_cfg_t clock_divider_config = {
        .enHclkDiv = ClkSysclkDiv1,                            // HCLK  = 8 MHz (CPU)
        .enExclkDiv = restore ? ClkSysclkDiv1 : ClkSysclkDiv2, // EXCLK = 8 / 4 MHz (SDIO)
        .enPclk0Div = ClkSysclkDiv1,                           // PCLK0 = 8 MHz (Timer6)
        .enPclk1Div = ClkSysclkDiv1,                           // PCLK1 = 8 MHz (USART, SPI, I2S, Timer0, TimerA)
        .enPclk2Div = ClkSysclkDiv1,                           // PCLK2 = 8 MHz (ADC)
        .enPclk3Div = ClkSysclkDiv1,                           // PCLK3 = 8 MHz (I2C, WDT)
        .enPclk4Div = ClkSysclkDiv1,                           // PCLK4 = 8 MHz (ADC ctl)
    };
    CLK_SysClkConfig(&clock_divider_config);
  }

  void apply()
  {
    _apply(false);
  }

  void restore()
  {
#if SKIP_CLOCK_RESTORE != 1
    _apply(true);
#endif
  }

  void preconfigure_app_sysclk()
  {
#if APP_PRECONFIGURE_SYSTEM_CLOCK == 1
    // Set wait cycles, as we are about to switch to 200 MHz HCLK
    internal::configure_flash_wait_cycles();
    internal::configure_sram_wait_cycles();

    // Configure MPLLp to 200 MHz output, assuming 8 MHz XTAL input.
    // - M = 1   => 8 MHz / 1 = 8 MHz
    // - N = 50  => 8 MHz * 50 = 400 MHz
    // - P = 2   => 400 MHz / 2 = 200 MHz (sysclk)
    // - Q,R = 4 => 400 MHz / 4 = 100 MHz (dont care)
    stc_clk_mpll_cfg_t pllConf = {
        .PllpDiv = 2u, // P
        .PllqDiv = 4u, // Q
        .PllrDiv = 4u, // R
        .plln = 50u,   // N
        .pllmDiv = 1u, // M
    };
    internal::configure_xtal();
    internal::configure_mpll(ClkPllSrcXTAL, &pllConf);

    // Setup clock divisors for sysclk = 200 MHz:
    // Note: PCLK1 is used for step+temp timers, and need to be kept at 50 MHz (until there is a better solution)
    stc_clk_sysclk_cfg_t sysClkConf = {
        .enHclkDiv = ClkSysclkDiv1,  // HCLK  = 200 MHz (CPU)
        .enExclkDiv = ClkSysclkDiv2, // EXCLK = 100 MHz (SDIO)
        .enPclk0Div = ClkSysclkDiv1, // PCLK0 = 200 MHz (Timer6 (not used))
        .enPclk1Div = ClkSysclkDiv4, // PCLK1 = 50 MHz (USART, SPI, I2S, Timer0 (step+temp), TimerA (Servo))
        .enPclk2Div = ClkSysclkDiv4, // PCLK2 = 50 MHz (ADC)
        .enPclk3Div = ClkSysclkDiv4, // PCLK3 = 50 MHz (I2C, WDT)
        .enPclk4Div = ClkSysclkDiv2, // PCLK4 = 100 MHz (ADC ctl)
    };
    CLK_SysClkConfig(&sysClkConf);

    // Set power mode for switch from Low Speed (8MHz) to High Performance (200MHz) clock.
    // the logic here is based on the HC32 Arduino core's power_mode_update, but simplified to only handle this specific case.

    // Low Speed -> High Performance, available before clock switch
    // refer to Section 5.4.1-5
    if (Ok != PWC_LS2HP())
    {
      for (;;)
        ;
    }

    // Switch to MPLL as sysclk source
    CLK_SetSysClkSource(CLKSysSrcMPLL);

    // Update GPIO wait cycles for HCLK = 200 MHz
    // see reference manual Section 9.4.8 "Public Control Register (PCCR)"
    PORT_Unlock();
    M4_PORT->PCCR_f.RDWT = 3; // HCLK >= 126 MHz
    PORT_Lock();
#endif // APP_PRECONFIGURE_SYSTEM_CLOCK == 1
  }
} // namespace sysclock
