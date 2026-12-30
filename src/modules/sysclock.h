#pragma once

namespace sysclock
{
  /**
   * @brief configure the system clock source
   */
  void apply();

  /**
   * @brief restore the system clock source to defaults
   */
  void restore();

  /**
   * @brief preconfigure the system clock for the application to 200MHz.
   */
  void preconfigure_app_sysclk();
} // namespace sysclock
