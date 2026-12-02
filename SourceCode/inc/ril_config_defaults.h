/**
 * @file ril_config_defaults.h
 * @brief Default compile-time configuration for RIL.
 *
 * Consumers can override any setting either by:
 *   1. Providing a "ril_config.h" file on the compiler include path (detected
 *      automatically via __has_include, or by defining RIL_USE_CONFIG_HEADER=1).
 *   2. Passing preprocessor -D flags (CMake options, Keil/IAR defines, etc.).
 */

#ifndef _RIL_CONFIG_DEFAULTS_H_
#define _RIL_CONFIG_DEFAULTS_H_

#if defined(RIL_USE_CONFIG_HEADER)
#if RIL_USE_CONFIG_HEADER
#include "ril_config.h"
#endif
#elif defined(__has_include)
#if __has_include("ril_config.h")
#include "ril_config.h"
#endif
#endif

/** Enable CMSIS-RTOS v2 mutex and tick/delay integration (1 = enabled, 0 = bare-metal) */
#ifndef RIL_USE_OS
#define RIL_USE_OS 0
#endif

/** Enable RIL logging macros (1 = enabled, 0 = disabled) */
#ifndef RIL_LOG_ENABLE
#define RIL_LOG_ENABLE 0
#endif

/** Enable default STM32 UARTStream transport backend (1 = enabled, 0 = custom/host transport) */
#ifndef RIL_TRANSPORT_UARTSTREAM
#define RIL_TRANSPORT_UARTSTREAM 1
#endif

/** Transport RX/TX ring buffer sizes in bytes */
#ifndef RIL_RX_STREAM_SIZE
#define RIL_RX_STREAM_SIZE 512
#endif

#ifndef RIL_TX_STREAM_SIZE
#define RIL_TX_STREAM_SIZE 512
#endif

/** Maximum AT/URC single-line buffer length in bytes */
#ifndef RIL_LINE_LEN
#define RIL_LINE_LEN 512
#endif

/** Compact circular byte-ring buffer size (bytes) for AT-time URC queuing */
#ifndef RIL_URC_RING_SIZE
#define RIL_URC_RING_SIZE 1024u
#endif

/** @deprecated Legacy URC queue slot count (retained for ril_config.h compatibility; superseded by RIL_URC_RING_SIZE) */
#ifndef RIL_URC_QUEUE_SIZE
#define RIL_URC_QUEUE_SIZE 8u
#endif

/** AT sync retry count inside RIL_deInitialize() */
#ifndef RIL_INIT_RETRY
#define RIL_INIT_RETRY 10
#endif

/** Settling delay (ms) after RIL_PowerRestart() during initialization */
#ifndef RIL_POWER_RESTART_DELAY_MS
#define RIL_POWER_RESTART_DELAY_MS 1000u
#endif

/** Send AT+CTZU=1 (automatic network time zone update) during initialization */
#ifndef RIL_INIT_ENABLE_CTZU
#define RIL_INIT_ENABLE_CTZU 0
#endif

/** Default activation flag for URC_QIND_CSQ in ril_urc.h */
#ifndef RIL_URC_QIND_CSQ_DEFAULT
#define RIL_URC_QIND_CSQ_DEFAULT 0
#endif

/* ============================================================================
 * Logging Macro Defaults
 * ========================================================================== */
#if RIL_LOG_ENABLE
#if !defined(RIL_LOG_TRACE) && !defined(RIL_LOG_WARN) && !defined(RIL_LOG_ERROR) &&                 \
    !defined(RIL_LOG_DEBUG) && !defined(RIL_LOG_INFO)
#include "log.h"
#endif

#ifndef RIL_LOG_TRACE
#define RIL_LOG_TRACE(fmt, ...) logTrace(fmt, ##__VA_ARGS__)
#endif
#ifndef RIL_LOG_WARN
#define RIL_LOG_WARN(fmt, ...) logWarn(fmt, ##__VA_ARGS__)
#endif
#ifndef RIL_LOG_ERROR
#define RIL_LOG_ERROR(fmt, ...) logError(fmt, ##__VA_ARGS__)
#endif
#ifndef RIL_LOG_DEBUG
#define RIL_LOG_DEBUG(fmt, ...) logDebug(fmt, ##__VA_ARGS__)
#endif
#ifndef RIL_LOG_INFO
#define RIL_LOG_INFO(fmt, ...) logInfo(fmt, ##__VA_ARGS__)
#endif
#else
#ifndef RIL_LOG_TRACE
#define RIL_LOG_TRACE(fmt, ...) ((void) 0)
#endif
#ifndef RIL_LOG_WARN
#define RIL_LOG_WARN(fmt, ...) ((void) 0)
#endif
#ifndef RIL_LOG_ERROR
#define RIL_LOG_ERROR(fmt, ...) ((void) 0)
#endif
#ifndef RIL_LOG_DEBUG
#define RIL_LOG_DEBUG(fmt, ...) ((void) 0)
#endif
#ifndef RIL_LOG_INFO
#define RIL_LOG_INFO(fmt, ...) ((void) 0)
#endif
#endif

#endif // _RIL_CONFIG_DEFAULTS_H_
