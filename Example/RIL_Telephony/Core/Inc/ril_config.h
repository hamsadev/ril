#ifndef _RIL_CONFIG_H_
#define _RIL_CONFIG_H_

/**
 * Example RIL configuration for STM32F407ZGTx (bare-metal + SerialLog on UART5).
 * Guarded with #ifndef so compiler -D flags (e.g., from CMake) override cleanly.
 */

#ifndef RIL_USE_OS
#define RIL_USE_OS 0
#endif

#ifndef RIL_LOG_ENABLE
#define RIL_LOG_ENABLE 1
#endif

#ifndef RIL_TRANSPORT_UARTSTREAM
#define RIL_TRANSPORT_UARTSTREAM 1
#endif

#ifndef RIL_RX_STREAM_SIZE
#define RIL_RX_STREAM_SIZE 512
#endif

#ifndef RIL_TX_STREAM_SIZE
#define RIL_TX_STREAM_SIZE 512
#endif

#ifndef RIL_LINE_LEN
#define RIL_LINE_LEN 512
#endif

#ifndef RIL_URC_QUEUE_SIZE
#define RIL_URC_QUEUE_SIZE 8u
#endif

#ifndef RIL_POWER_RESTART_DELAY_MS
#define RIL_POWER_RESTART_DELAY_MS 13000u
#endif

#ifndef RIL_INIT_ENABLE_CTZU
#define RIL_INIT_ENABLE_CTZU 0
#endif

#ifndef RIL_URC_QIND_CSQ_DEFAULT
#define RIL_URC_QIND_CSQ_DEFAULT 0
#endif

#endif /* _RIL_CONFIG_H_ */
