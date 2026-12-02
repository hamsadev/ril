/**
 * @file ril_transport.h
 * @brief Lightweight transport and platform timing abstraction for RIL.
 *
 * Allows RIL core and protocol modules to operate over STM32 UARTStream (default)
 * or any custom/mock transport (e.g., host unit tests or other MCUs).
 */

#ifndef _RIL_TRANSPORT_H_
#define _RIL_TRANSPORT_H_

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Transport & timing operations required by the RIL core engine.
 *
 * Return conventions:
 *   - write / flush / readBytes: 0 on success, >0 for non-fatal busy/in-transmit, <0 on error
 *   - available / txSpace / txPending / readUntilChar / readUntilPattern: byte counts
 */
typedef struct {
    int32_t (*write)(const uint8_t* data, uint32_t len, void* ctx);
    int32_t (*flush)(void* ctx);
    uint32_t (*available)(void* ctx);
    int32_t (*readBytes)(uint8_t* buf, uint32_t len, void* ctx);
    uint32_t (*readUntilChar)(uint8_t ch, uint8_t* buf, uint32_t maxLen, void* ctx);
    uint32_t (*readUntilPattern)(const uint8_t* pat, uint32_t patLen, uint8_t* buf,
                                 uint32_t maxLen, void* ctx);
    uint32_t (*txSpace)(void* ctx);
    uint32_t (*txPending)(void* ctx);
    uint32_t (*getTickMs)(void* ctx);
    void (*delayMs)(uint32_t ms, void* ctx);
    void* ctx;
} RIL_Transport;

#endif // _RIL_TRANSPORT_H_
