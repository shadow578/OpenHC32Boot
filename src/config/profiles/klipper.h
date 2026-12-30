//
// OpenHC32Boot profile targeting klipper boot.
// this Profile is recommended for use with klipper firmware.
//
#pragma once
#include "../../config_options.h"
#include "../board.h"

// don't log the update metadata
#ifndef LOG_METADATA
  #define LOG_METADATA 0
#endif

// log info and error messages
#ifndef LOG_LEVEL
  #define LOG_LEVEL LOG_LEVEL_INFO
#endif

// disable the fault handler, removing the fault handler code
#ifndef ENABLE_FAULT_HANDLER
  #define ENABLE_FAULT_HANDLER 0
#endif

// lowest app base address for klipper is 0x8000
#ifndef APP_BASE_ADDRESS
  #define APP_BASE_ADDRESS 0x8000
#endif

// klipper expects 200Mhz system clock from the bootloader
#ifndef APP_PRECONFIGURE_SYSTEM_CLOCK
  #define APP_PRECONFIGURE_SYSTEM_CLOCK 1
#endif

#ifndef SKIP_CLOCK_RESTORE
  #define SKIP_CLOCK_RESTORE 1
#endif

// klipper doesn't use full interrupt table
#ifndef PRE_CHECK_LEVEL
  #define PRE_CHECK_LEVEL PRE_CHECK_MINIMAL
#endif

// everything else matches the full feature profile
#include "full.h"
