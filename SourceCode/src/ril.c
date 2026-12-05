/**
 * @file ril.c
 * @author Hamid Salehi (hamsame.dev@gmail.com)
 * @brief RIL core AT command engine, URC parser/queue, and transport integration.
 * @version 0.2
 * @date 2023-08-22
 *
 * @copyright Copyright (c) 2023 Hamid Salehi
 *
 */

#include "ril.h"
#include "ril_urc.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#if RIL_USE_OS
#include "cmsis_os2.h"
#endif

static const char* const URC_STRINGS[] = {
#define X(name, str, cmd, flag) str,
    URC_LIST
#undef X
};

static const char* const URC_AT_COMMANDS[] = {
#define X(name, str, cmd, flag) cmd,
    URC_LIST
#undef X
};

static const uint8_t URC_ENABLE_FLAGS[] = {
#define X(name, str, cmd, flag) flag,
    URC_LIST
#undef X
};

#define _RIL_ERROR_SET(ERRCODE) rilCtx.error = ERRCODE;
#define _RIL_ERROR_RESET() rilCtx.error = 0;

static const char CRLF[] = "\r\n";
static const uint8_t CRLFLen = sizeof(CRLF) - 1;

typedef struct {
    const RIL_Transport* transport;
    RILState state;
    RIL_URCIndicationCallback urcIndicationCallback;
    RIL_PowerCommandCallback powerCommandCallback;
    RIL_OperationMode operationMode;
    uint16_t expectedBytes; // expected bytes to receive in binary mode
    uint16_t error;
    uint8_t urcRing[RIL_URC_RING_SIZE];
    RIL_URCInfo urcInfo;
    char atCmdBuf[RIL_LINE_LEN];
    char atLineCache[RIL_LINE_LEN];
    volatile uint16_t urcHead;
    volatile uint16_t urcTail;
    volatile uint16_t urcUsed;
    uint8_t initialized : 1;
    uint8_t urcReady : 1;
#if RIL_USE_OS
    osMutexId_t mutex;
    osMutexAttr_t mutex_attr;
#endif
} RILContext;

static RILContext rilCtx;

static bool _isOwnCommandResponse(const char* atCmd, const char* line) {
    if (atCmd == NULL || line == NULL || strncmp(atCmd, "AT+", 3) != 0 || line[0] != '+') {
        return false;
    }
    const char* cmdName = atCmd + 2;
    size_t nameLen = 0;
    while (cmdName[nameLen] != '\0' && cmdName[nameLen] != '?' && cmdName[nameLen] != '=' &&
           cmdName[nameLen] != '\r' && cmdName[nameLen] != '\n') {
        nameLen++;
    }
    if (nameLen <= 1u) {
        return false;
    }
    /* "line" is the response and begins with '+', while cmdName points at the
     * command name without the '+'. Compare past the '+' and index accordingly. */
    return strncmp(line + 1, cmdName, nameLen) == 0 &&
           (line[nameLen + 1u] == ':' || line[nameLen + 1u] == '\0' ||
            line[nameLen + 1u] == ' ');
}

static int16_t _lineIsError(const char* line, uint32_t len, uint16_t* errCode);
static bool _lineIsURC(const char* line);
static bool RIL_ParseURC(char* line, RIL_URCInfo* urcInfo);
static int32_t okRespCallback(char* line, uint32_t len, void* userData);
static void RIL_PowerRestart(RIL_PowerCommandCallback powerCommandCb);
static void _RIL_Lock(void);
static void _RIL_Unlock(void);

// Helper functions for common operations
static RIL_ATSndError _RIL_AcquireAccess(void);
static void _RIL_ReleaseAccess(bool resetOperationMode);
static uint32_t _RIL_GetCurrentTick(void);
static void _RIL_Delay(uint32_t ms);
static RIL_ATSndError _RIL_WaitForResponse(char* lineCache, uint32_t timeOut,
                                           Callback_ATResponse atRsp_callBack, void* userData,
                                           bool checkEcho, const char* echoCmd, uint32_t echoLen);

static void _ringWrite(const uint8_t* src, uint16_t len) {
    uint16_t first = (uint16_t) (RIL_URC_RING_SIZE - rilCtx.urcHead);
    if (first > len) {
        first = len;
    }
    memcpy(&rilCtx.urcRing[rilCtx.urcHead], src, first);
    if (len > first) {
        memcpy(&rilCtx.urcRing[0], src + first, (size_t) (len - first));
    }
    rilCtx.urcHead = (uint16_t) ((rilCtx.urcHead + len) % RIL_URC_RING_SIZE);
    rilCtx.urcUsed = (uint16_t) (rilCtx.urcUsed + len);
}

static void _ringRead(uint8_t* dst, uint16_t len) {
    uint16_t first = (uint16_t) (RIL_URC_RING_SIZE - rilCtx.urcTail);
    if (first > len) {
        first = len;
    }
    memcpy(dst, &rilCtx.urcRing[rilCtx.urcTail], first);
    if (len > first) {
        memcpy(dst + first, &rilCtx.urcRing[0], (size_t) (len - first));
    }
    rilCtx.urcTail = (uint16_t) ((rilCtx.urcTail + len) % RIL_URC_RING_SIZE);
    rilCtx.urcUsed = (uint16_t) (rilCtx.urcUsed - len);
}

static void _RIL_EnqueueUrc(const char* line) {
    if (line == NULL || !rilCtx.urcReady) {
        return;
    }
    size_t rawLen = strlen(line);
    if (rawLen == 0u) {
        return;
    }
    uint16_t len = (rawLen >= (size_t) RIL_LINE_LEN) ? (uint16_t) (RIL_LINE_LEN - 1u)
                                                     : (uint16_t) rawLen;
    uint16_t needed = (uint16_t) (2u + len);
    uint16_t freeSpace = (uint16_t) (RIL_URC_RING_SIZE - rilCtx.urcUsed);
    if (needed > freeSpace) {
        RIL_LOG_ERROR("URC ring full, dropping: %s", line);
        return;
    }

    RIL_LOG_DEBUG("URC received: %s", line);
    uint8_t hdr[2];
    hdr[0] = (uint8_t) (len & 0xFFu);
    hdr[1] = (uint8_t) ((len >> 8) & 0xFFu);
    _ringWrite(hdr, 2u);
    _ringWrite((const uint8_t*) line, len);
}

static bool _RIL_DequeueUrcLocked(char* outLine, size_t outSize) {
    if (outLine == NULL || outSize == 0u || !rilCtx.initialized || rilCtx.state != RIL_READY ||
        rilCtx.urcUsed < 2u) {
        return false;
    }
    uint8_t hdr[2];
    _ringRead(hdr, 2u);
    uint16_t len = (uint16_t) hdr[0] | (uint16_t) ((uint16_t) hdr[1] << 8);
    if (len > rilCtx.urcUsed) {
        rilCtx.urcHead = 0u;
        rilCtx.urcTail = 0u;
        rilCtx.urcUsed = 0u;
        return false;
    }
    if ((size_t) len < outSize) {
        _ringRead((uint8_t*) outLine, len);
        outLine[len] = '\0';
    } else {
        uint16_t readLen = (uint16_t) (outSize - 1u);
        _ringRead((uint8_t*) outLine, readLen);
        outLine[readLen] = '\0';
        uint16_t skip = (uint16_t) (len - readLen);
        rilCtx.urcTail = (uint16_t) ((rilCtx.urcTail + skip) % RIL_URC_RING_SIZE);
        rilCtx.urcUsed = (uint16_t) (rilCtx.urcUsed - skip);
    }
    RIL_LOG_DEBUG("URC dequeued: %s", outLine);
    return true;
}

RILState RIL_GetState(void) {
    return rilCtx.state;
}

RIL_OperationMode RIL_GetOperationMode(uint16_t* expectedBytes) {
    if (expectedBytes != NULL) {
        *expectedBytes = rilCtx.expectedBytes;
    }
    return rilCtx.operationMode;
}

void RIL_SetOperationNormal(void) {
    rilCtx.operationMode = RIL_OperationMode_Normal;
    rilCtx.expectedBytes = 0;
}

void RIL_SetOperationBinary(uint16_t expectedBytes) {
    rilCtx.operationMode = RIL_OperationMode_Binary;
    rilCtx.expectedBytes = expectedBytes;
}

void RIL_resetContext(void) {
#if RIL_USE_OS
    if (rilCtx.mutex != NULL) {
        osMutexDelete(rilCtx.mutex);
    }
#endif
    memset(&rilCtx, 0, sizeof(rilCtx));
    rilCtx.error = RIL_AT_UNINITIALIZED;
    rilCtx.state = RIL_READY;
    rilCtx.operationMode = RIL_OperationMode_Normal;
}

RIL_ATSndError RIL_deInitialize(void) {
    RIL_ATSndError atErrCode;

    uint16_t tryCount = RIL_INIT_RETRY;
    while (tryCount--) {
        /* Start AT SYNC: Send AT every 500ms, if receive OK, SYNC success,
           if no OK return after sending AT RIL_INIT_RETRY times, SYNC fail */
        atErrCode = RIL_SendATCmd("AT", 2, okRespCallback, NULL, 500);
        if (atErrCode == RIL_AT_SUCCESS) {
            /* Use ATE1 to enable echo mode */
            RIL_SendATCmd(RIL_STR("ATE1"), okRespCallback, NULL, 500);

            /* Use AT+CMEE=1 to enable result code */
            RIL_SendATCmd(RIL_STR("AT+CMEE=1"), okRespCallback, NULL, 500);

            // Use ATV1 to set the response format
            RIL_SendATCmd(RIL_STR("ATV1"), okRespCallback, NULL, 500);

#if RIL_INIT_ENABLE_CTZU
            // Enable automatic time zone update via NITZ
            RIL_SendATCmd(RIL_STR("AT+CTZU=1"), okRespCallback, NULL, 500);
#endif

            // URC activation
            if (rilCtx.urcIndicationCallback) {
                RIL_SendATCmd(RIL_STR("AT+QURCCFG=\"urcport\",\"uart1\""), okRespCallback, NULL,
                              500);

                for (size_t i = 0; i < URC_MAX; i++) {
                    if (URC_ENABLE_FLAGS[i] && URC_AT_COMMANDS[i] != NULL) {
                        RIL_SendATCmd(URC_AT_COMMANDS[i], strlen(URC_AT_COMMANDS[i]),
                                      okRespCallback, NULL, 500);
                    }
                }
            }

            return RIL_AT_SUCCESS;
        }
    }
    return RIL_AT_FAILED;
}

RIL_ATSndError RIL_initializeWithTransport(const RIL_Transport* transport,
                                           RIL_URCIndicationCallback urcCb,
                                           RIL_PowerCommandCallback powerCommandCb,
                                           RIL_InitialResultCallback initialResultCb) {
    if (transport == NULL || transport->write == NULL || transport->flush == NULL ||
        transport->available == NULL || transport->readBytes == NULL ||
        transport->readUntilChar == NULL || transport->readUntilPattern == NULL ||
        transport->txSpace == NULL || transport->txPending == NULL ||
        transport->getTickMs == NULL || transport->delayMs == NULL) {
        return RIL_AT_INVALID_PARAM;
    }

    if (rilCtx.initialized) {
        if (initialResultCb) {
            initialResultCb(RIL_AT_SUCCESS);
        }
        return RIL_AT_SUCCESS;
    }

    rilCtx.transport = transport;
    rilCtx.urcIndicationCallback = urcCb;
    rilCtx.powerCommandCallback = powerCommandCb;
    rilCtx.error = RIL_AT_UNINITIALIZED;
    rilCtx.state = RIL_READY;
    rilCtx.urcHead = 0u;
    rilCtx.urcTail = 0u;
    rilCtx.urcUsed = 0u;
    rilCtx.urcReady = 0u;
    rilCtx.operationMode = RIL_OperationMode_Normal;
    rilCtx.expectedBytes = 0;
    rilCtx.initialized = 1u;

#if RIL_USE_OS
    // Initialize mutex for thread-safe access
    rilCtx.mutex_attr.name = "RIL_Mutex";
    rilCtx.mutex_attr.attr_bits = osMutexRecursive;
    rilCtx.mutex = osMutexNew(&rilCtx.mutex_attr);
    if (rilCtx.mutex == NULL) {
        rilCtx.initialized = 0u;
        return RIL_AT_FAILED;
    }
#endif

    // Initialize with optional power management and restart logic
    uint8_t retryCount = 0;
    bool moduleRestarted = (rilCtx.powerCommandCallback == NULL);

    while (retryCount < 3) {
        if (RIL_deInitialize() == RIL_AT_SUCCESS) {
            if (moduleRestarted) {
                rilCtx.urcReady = 1u;
                if (initialResultCb) {
                    initialResultCb(RIL_AT_SUCCESS);
                }
                return RIL_AT_SUCCESS;
            }
        }

        if (rilCtx.powerCommandCallback != NULL) {
            // Restart modem once on initial sync or after failure, then settle
            RIL_PowerRestart(rilCtx.powerCommandCallback);
            if (RIL_POWER_RESTART_DELAY_MS > 0u) {
                _RIL_Delay(RIL_POWER_RESTART_DELAY_MS);
            }
            moduleRestarted = true;
        }
        retryCount++;
    }

    if (initialResultCb) {
        initialResultCb(RIL_AT_TIMEOUT);
    }
    return RIL_AT_TIMEOUT;
}

void RIL_ServiceRoutine(void) {
    if (!rilCtx.initialized || rilCtx.transport == NULL) {
        return;
    }

    // Drain URCs that arrived while an AT command was in progress
    for (;;) {
        _RIL_Lock();
        if (!rilCtx.initialized || rilCtx.state != RIL_READY ||
            !_RIL_DequeueUrcLocked(rilCtx.atLineCache, sizeof(rilCtx.atLineCache))) {
            _RIL_Unlock();
            break;
        }
        bool parsed = RIL_ParseURC(rilCtx.atLineCache, &rilCtx.urcInfo);
        if (parsed) {
            RIL_LOG_TRACE("Queued URC detected: %u (params=%u)", rilCtx.urcInfo.urcType,
                          rilCtx.urcInfo.paramCount);
        }
        _RIL_Unlock();

        if (parsed && rilCtx.urcIndicationCallback != NULL) {
            rilCtx.urcIndicationCallback(&rilCtx.urcInfo);
        }
    }

    // Only process direct URCs when RIL is ready (not busy with AT command)
    _RIL_Lock();
    if (rilCtx.state == RIL_READY && rilCtx.transport->available(rilCtx.transport->ctx) > 0u) {
        uint32_t len = rilCtx.transport->readUntilPattern(
            (const uint8_t*) CRLF, CRLFLen, (uint8_t*) rilCtx.atLineCache, RIL_LINE_LEN,
            rilCtx.transport->ctx);
        if (len > CRLFLen) {
            len -= CRLFLen;
            if (len > 0u && rilCtx.atLineCache[len - 1u] == '\r') {
                len--;
            }
            rilCtx.atLineCache[len] = 0; // Null-terminate the received line

            RIL_LOG_TRACE("RIL_ServiceRoutine received: %s", rilCtx.atLineCache);

            if (rilCtx.urcReady) {
                bool urcDetected =
                    RIL_ParseURC(rilCtx.atLineCache, &rilCtx.urcInfo); // Parse URC parameters
                if (urcDetected) {
                    RIL_LOG_TRACE("URC detected: %u (params=%u)", rilCtx.urcInfo.urcType,
                                  rilCtx.urcInfo.paramCount);
                    if (rilCtx.urcIndicationCallback != NULL) {
                        _RIL_Unlock();
                        rilCtx.urcIndicationCallback(&rilCtx.urcInfo); // Call user-defined callback
                        return;
                    }
                }
            }
        }
    }
    _RIL_Unlock();
}

// ============================================================================
// Helper Functions for Common Operations
// ============================================================================

/**
 * @brief Get current system tick in milliseconds
 */
static uint32_t _RIL_GetCurrentTick(void) {
    return rilCtx.transport->getTickMs(rilCtx.transport->ctx);
}

/**
 * @brief Delay for specified milliseconds
 */
static void _RIL_Delay(uint32_t ms) {
    rilCtx.transport->delayMs(ms, rilCtx.transport->ctx);
}

/**
 * @brief Acquire exclusive access to RIL and validate initialization
 * @return RIL_AT_SUCCESS if acquired, RIL_AT_UNINITIALIZED otherwise
 */
static RIL_ATSndError _RIL_AcquireAccess(void) {
    _RIL_ERROR_RESET();
    _RIL_Lock();

    if (!rilCtx.initialized || rilCtx.transport == NULL) {
        _RIL_Unlock();
        return RIL_AT_UNINITIALIZED;
    }

    rilCtx.state = RIL_BUSY;
    return RIL_AT_SUCCESS;
}

/**
 * @brief Release RIL access and reset state
 * @param resetOperationMode If true, reset operation mode to normal
 */
static void _RIL_ReleaseAccess(bool resetOperationMode) {
    rilCtx.state = RIL_READY;
    if (resetOperationMode) {
        RIL_SetOperationNormal();
    }
    _RIL_Unlock();
}

/**
 * @brief Wait for and process response from module
 * @param lineCache Buffer to store response line
 * @param timeOut Absolute timeout tick value
 * @param atRsp_callBack Response callback function
 * @param userData User data for callback
 * @param checkEcho If true, check for command echo
 * @param echoCmd Command string to match for echo (only used if checkEcho is true)
 * @param echoLen Length of echoCmd
 * @return RIL_AT_SUCCESS, RIL_AT_FAILED, or RIL_AT_TIMEOUT
 */
static RIL_ATSndError _RIL_WaitForResponse(char* lineCache, uint32_t timeOut,
                                           Callback_ATResponse atRsp_callBack, void* userData,
                                           bool checkEcho, const char* echoCmd, uint32_t echoLen) {
    bool echoSeen = !checkEcho; // If not checking echo, consider it already seen

    while ((int32_t) (timeOut - _RIL_GetCurrentTick()) > 0) {
        if (rilCtx.transport->available(rilCtx.transport->ctx) > 0u) {
            uint32_t len = rilCtx.transport->readUntilPattern(
                (const uint8_t*) CRLF, CRLFLen, (uint8_t*) lineCache, RIL_LINE_LEN,
                rilCtx.transport->ctx);

            if (len > CRLFLen) {
                len -= CRLFLen;
                if (len > 0u && lineCache[len - 1u] == '\r') {
                    len--;
                }
                lineCache[len] = 0;

                // Check for echo if needed
                if (checkEcho && !echoSeen) {
                    if (_lineIsURC(lineCache)) {
                        _RIL_EnqueueUrc(lineCache);
                        continue;
                    }
                    if (echoCmd != NULL && len == echoLen && strncmp(lineCache, echoCmd, len) == 0) {
                        RIL_LOG_TRACE("Echo seen: %s", lineCache);
                        echoSeen = true;
                        continue;
                    }
                    // No echo (e.g., ATE0); treat this line as a direct response
                    echoSeen = true;
                }

                if (echoSeen) {
                    // Check for error response
                    uint16_t errCode = 0;
                    _RIL_ERROR_SET(0);
                    if (_lineIsError(lineCache, len, &errCode) > 0) {
                        RIL_LOG_ERROR("Error response: %s", lineCache);
                        _RIL_ERROR_SET(errCode);
                        return RIL_AT_FAILED;
                    }

                    // Process through callback if provided
                    if (atRsp_callBack != NULL) {
                        bool allPrintable = true;
                        for (uint32_t i = 0; i < len; i++) {
                            if ((uint8_t) lineCache[i] >= 127u) {
                                allPrintable = false;
                                break;
                            }
                        }
                        if (allPrintable) {
                            RIL_LOG_TRACE("Response: %s", lineCache);
                        }

                        int32_t ret = atRsp_callBack(lineCache, len, userData);
                        if (ret == RIL_ATRSP_CONTINUE) {
                            if (_lineIsURC(lineCache)) {
                                _RIL_EnqueueUrc(lineCache);
                            }
                            continue;
                        }
                        if (ret == RIL_ATRSP_FAILED) {
                            return RIL_AT_FAILED;
                        }
                    }
                }

                return RIL_AT_SUCCESS;
            }
        }
        _RIL_Delay(1);
    }

    RIL_LOG_TRACE("Response timeout");
    return RIL_AT_TIMEOUT;
}

/**
 * @brief Send chunked binary data with buffer management
 * @param data Data to send
 * @param dataLen Length of data
 * @return 0 on success, negative error code otherwise
 */
static int32_t _RIL_SendChunkedData(const uint8_t* data, uint32_t dataLen) {
    uint32_t totalSent = 0;

    while (totalSent < dataLen) {
        uint32_t availableSpace = rilCtx.transport->txSpace(rilCtx.transport->ctx);
        uint32_t remainingData = dataLen - totalSent;
        uint32_t chunkSize = (remainingData < availableSpace) ? remainingData : availableSpace;

        if (chunkSize == 0u) {
            RIL_LOG_TRACE("Buffer full, waiting for space...");
            uint32_t waitStart = _RIL_GetCurrentTick();
            while (rilCtx.transport->txSpace(rilCtx.transport->ctx) == 0u) {
                if ((_RIL_GetCurrentTick() - waitStart) > 5000u) {
                    RIL_LOG_ERROR("Timeout waiting for buffer space");
                    return -1;
                }
                _RIL_Delay(10);
            }
            continue;
        }

        int32_t err = rilCtx.transport->write(data + totalSent, chunkSize, rilCtx.transport->ctx);
        if (err < 0) {
            RIL_LOG_ERROR("Failed to write chunk: %u bytes at offset %u, error=%d", chunkSize,
                          totalSent, (int) err);
            return err;
        }

        totalSent += chunkSize;
        RIL_LOG_TRACE("Chunk written: %u bytes (total: %u/%u)", chunkSize, totalSent, dataLen);

        err = rilCtx.transport->flush(rilCtx.transport->ctx);
        if (err < 0) {
            RIL_LOG_ERROR("Failed to flush: error=%d", (int) err);
            return err;
        }
    }

    return 0;
}

/**
 * @brief Wait for all pending data to be transmitted
 * @param dataLen Length of data sent (used for timeout calculation)
 * @return 0 on success, negative error code otherwise
 */
static int32_t _RIL_WaitForTransmitComplete(uint32_t dataLen) {
    uint32_t flushTimeout = (dataLen / 10u) + 2000u;
    uint32_t flushStart = _RIL_GetCurrentTick();
    uint32_t lastPending = rilCtx.transport->txPending(rilCtx.transport->ctx);
    uint32_t stuckCount = 0;
    const uint32_t progressCheckInterval = 10;

    while (rilCtx.transport->txPending(rilCtx.transport->ctx) > 0u) {
        if ((_RIL_GetCurrentTick() - flushStart) > flushTimeout) {
            RIL_LOG_ERROR("Transmission timeout: %u bytes still pending",
                          rilCtx.transport->txPending(rilCtx.transport->ctx));
            return -1;
        }

        uint32_t currentPending = rilCtx.transport->txPending(rilCtx.transport->ctx);
        if (currentPending == lastPending) {
            stuckCount++;
            if (stuckCount > 100u) {
                RIL_LOG_ERROR("Transmission stuck: %u bytes pending, no progress for 1s",
                              currentPending);
                return -1;
            }
        } else {
            if (stuckCount > 0u) {
                RIL_LOG_TRACE("Progress: %u bytes remaining", currentPending);
            }
            stuckCount = 0;
            lastPending = currentPending;
        }

        _RIL_Delay(progressCheckInterval);
    }

    RIL_LOG_TRACE("All data transmitted successfully: %u bytes", dataLen);
    return 0;
}

// ============================================================================
// Main API Functions
// ============================================================================

static RIL_ATSndError _RIL_SendATCmdLocked(const char* atCmd, uint32_t atCmdLen,
                                            Callback_ATResponse atRsp_callBack,
                                            void* userData, bool waitForPrompt,
                                            uint32_t timeOut) {
    char* cmdBuf = rilCtx.atCmdBuf;
    char* lineCache = rilCtx.atLineCache;
    RIL_LOG_TRACE("Sending AT command: %s", atCmd);

    // Set default timeout if not specified (5 seconds)
    if (timeOut == 0u) {
        timeOut = 5000u;
    }
    uint32_t absoluteTimeout = _RIL_GetCurrentTick() + timeOut;

    // Prepare command: copy to buffer and append CRLF (bounds-checked, reserving CRLFLen + NUL)
    uint32_t maxCopy = (uint32_t) (sizeof(rilCtx.atCmdBuf) - CRLFLen - 1u);
    uint32_t copyLen = (atCmdLen < maxCopy) ? atCmdLen : maxCopy;
    memcpy(cmdBuf, atCmd, copyLen);
    memcpy(cmdBuf + copyLen, CRLF, CRLFLen);
    uint32_t cmdLen = copyLen + CRLFLen;
    cmdBuf[cmdLen] = '\0';

    // Send command
    int32_t txErr = rilCtx.transport->write((const uint8_t*) cmdBuf, cmdLen, rilCtx.transport->ctx);
    if (txErr >= 0) {
        txErr = rilCtx.transport->flush(rilCtx.transport->ctx);
    }
    if (txErr < 0) {
        RIL_LOG_TRACE("AT command send failed");
        return RIL_AT_FAILED;
    }

    // Wait for response with special handling for prompt and binary modes
    bool echoSeen = false;
    while ((int32_t) (absoluteTimeout - _RIL_GetCurrentTick()) > 0) {
        if (rilCtx.transport->available(rilCtx.transport->ctx) > 0u) {
            uint32_t len;

            // Check for prompt character if waiting for it
            if (waitForPrompt) {
                len = rilCtx.transport->readUntilChar((uint8_t) '>', (uint8_t*) lineCache,
                                                      RIL_LINE_LEN, rilCtx.transport->ctx);
                if (len > 0u) {
                    RIL_LOG_TRACE("Prompt character '>' detected");
                    return RIL_AT_SUCCESS;
                }
            }

            // Handle based on operation mode
            if (rilCtx.operationMode == RIL_OperationMode_Normal) {
                len = rilCtx.transport->readUntilPattern((const uint8_t*) CRLF, CRLFLen,
                                                         (uint8_t*) lineCache, RIL_LINE_LEN,
                                                         rilCtx.transport->ctx);
                if (len > CRLFLen) {
                    len -= CRLFLen;
                    if (len > 0u && lineCache[len - 1u] == '\r') {
                        len--;
                    }
                    lineCache[len] = 0;

                    if (waitForPrompt) {
                        /* Drain pre-prompt lines (e.g. leftover OK, echo, URCs) without
                         * treating them as prompt completion; abort only on error. */
                        uint16_t errCode = 0;
                        if (_lineIsError(lineCache, len, &errCode) > 0) {
                            RIL_LOG_ERROR("AT command failed: %s", atCmd);
                            _RIL_ERROR_SET(errCode);
                            return RIL_AT_FAILED;
                        }
                        if (_lineIsURC(lineCache) && !_isOwnCommandResponse(atCmd, lineCache)) {
                            _RIL_EnqueueUrc(lineCache);
                        }
                        if (atRsp_callBack != NULL) {
                            int32_t ret = atRsp_callBack(lineCache, len, userData);
                            if (ret == RIL_ATRSP_FAILED) {
                                return RIL_AT_FAILED;
                            }
                        }
                        continue;
                    }

                    // Check for command echo or out-of-band URC before echo
                    if (!echoSeen) {
                        if (_lineIsURC(lineCache)) {
                            _RIL_EnqueueUrc(lineCache);
                            continue;
                        }
                        if (len == copyLen && strncmp(lineCache, cmdBuf, copyLen) == 0) {
                            RIL_LOG_TRACE("Echo seen: %s", lineCache);
                            echoSeen = true;
                            continue;
                        }
                        // No echo (e.g., ATE0); process line directly as response
                        echoSeen = true;
                        RIL_LOG_TRACE("AT command response: %s", lineCache);
                    } else {
                        RIL_LOG_TRACE("AT command response: %s", lineCache);
                    }

                    if (echoSeen) {
                        // Check for error response
                        uint16_t errCode = 0;
                        _RIL_ERROR_SET(0);
                        if (_lineIsError(lineCache, len, &errCode) > 0) {
                            RIL_LOG_ERROR("AT command failed: %s", atCmd);
                            _RIL_ERROR_SET(errCode);
                            return RIL_AT_FAILED;
                        }

                        // Process through callback
                        if (atRsp_callBack != NULL) {
                            bool allPrintable = true;
                            for (uint32_t i = 0; i < len; i++) {
                                if ((uint8_t) lineCache[i] >= 127u) {
                                    allPrintable = false;
                                    break;
                                }
                            }
                            if (allPrintable) {
                                RIL_LOG_TRACE("AT command response: %s", lineCache);
                            }

                            int32_t ret = atRsp_callBack(lineCache, len, userData);
                            if (ret == RIL_ATRSP_CONTINUE) {
                                if (_lineIsURC(lineCache) && !_isOwnCommandResponse(atCmd, lineCache)) {
                                    _RIL_EnqueueUrc(lineCache);
                                    /* dispatched by RIL_ServiceRoutine */
                                }
                                continue;
                            }
                            if (ret == RIL_ATRSP_FAILED) {
                                return RIL_AT_FAILED;
                            }
                        }
                    }

                    RIL_LOG_TRACE("AT command success");
                    return RIL_AT_SUCCESS;
                } else if (waitForPrompt && len == CRLFLen) {
                    continue;
                }
            } else if (rilCtx.operationMode == RIL_OperationMode_Binary &&
                       rilCtx.expectedBytes > 0u) {
                // Binary mode: read available chunk capped by expectedBytes and lineCache size
                uint32_t avail = rilCtx.transport->available(rilCtx.transport->ctx);
                uint32_t chunk = rilCtx.expectedBytes;
                if (chunk > (uint32_t) RIL_LINE_LEN) {
                    chunk = (uint32_t) RIL_LINE_LEN;
                }
                if (chunk > avail) {
                    chunk = avail;
                }
                if (chunk > 0u) {
                    int32_t rxErr = rilCtx.transport->readBytes((uint8_t*) lineCache, chunk,
                                                                rilCtx.transport->ctx);
                    if (rxErr == 0) {
                        rilCtx.expectedBytes = (uint16_t) (rilCtx.expectedBytes - chunk);
                        if (rilCtx.expectedBytes == 0u) {
                            RIL_SetOperationNormal();
                        }
                        if (atRsp_callBack != NULL) {
                            int32_t ret = atRsp_callBack(lineCache, chunk, userData);
                            if (ret == RIL_ATRSP_CONTINUE) {
                                continue;
                            } else if (ret == RIL_ATRSP_SUCCESS) {
                                return RIL_AT_SUCCESS;
                            } else {
                                return RIL_AT_FAILED;
                            }
                        }
                        if (rilCtx.expectedBytes == 0u) {
                            return RIL_AT_SUCCESS;
                        }
                    }
                }
            }
        }
        _RIL_Delay(1);
    }

    RIL_LOG_TRACE("AT command timeout");
    return RIL_AT_TIMEOUT;
}

static RIL_ATSndError _RIL_SendBinaryDataLocked(const uint8_t* data, uint32_t dataLen,
                                                Callback_ATResponse atRsp_callBack,
                                                void* userData, uint32_t timeOut) {
    char* lineCache = rilCtx.atLineCache;
    RIL_LOG_TRACE("Sending raw data, length: %u", dataLen);

    // Set default timeout if not specified (3 minutes)
    if (timeOut == 0u) {
        timeOut = 180000u;
    }
    uint32_t absoluteTimeout = _RIL_GetCurrentTick() + timeOut;

    // Send data in chunks with buffer management
    int32_t streamErr = _RIL_SendChunkedData(data, dataLen);
    if (streamErr < 0) {
        RIL_LOG_TRACE("Binary data send failed");
        return RIL_AT_FAILED;
    }

    RIL_LOG_TRACE("All data written to buffer, waiting for transmission to complete...");

    // Wait for transmission to complete
    streamErr = _RIL_WaitForTransmitComplete(dataLen);
    if (streamErr < 0) {
        RIL_LOG_TRACE("Binary data transmission failed");
        return RIL_AT_FAILED;
    }

    // Wait for response using shared helper (no echo checking for binary data)
    RIL_ATSndError result =
        _RIL_WaitForResponse(lineCache, absoluteTimeout, atRsp_callBack, userData, false, NULL, 0);

    if (result == RIL_AT_SUCCESS) {
        RIL_LOG_TRACE("Binary data success");
    } else if (result == RIL_AT_TIMEOUT) {
        RIL_LOG_TRACE("Binary data timeout");
    } else {
        RIL_LOG_TRACE("Binary data failed");
    }

    return result;
}

RIL_ATSndError _RIL_SendATCmd(const char* atCmd, uint32_t atCmdLen,
                              Callback_ATResponse atRsp_callBack, void* userData,
                              bool waitForPrompt, uint32_t timeOut) {
    if (atCmd == NULL || atCmdLen == 0u) {
        return RIL_AT_INVALID_PARAM;
    }

    RIL_ATSndError accessResult = _RIL_AcquireAccess();
    if (accessResult != RIL_AT_SUCCESS) {
        return accessResult;
    }

    RIL_ATSndError result =
        _RIL_SendATCmdLocked(atCmd, atCmdLen, atRsp_callBack, userData, waitForPrompt, timeOut);
    _RIL_ReleaseAccess(true);
    return result;
}

RIL_ATSndError RIL_SendBinaryData(const uint8_t* data, uint32_t dataLen,
                                  Callback_ATResponse atRsp_callBack, void* userData,
                                  uint32_t timeOut) {
    if (data == NULL && dataLen > 0u) {
        return RIL_AT_INVALID_PARAM;
    }

    RIL_ATSndError accessResult = _RIL_AcquireAccess();
    if (accessResult != RIL_AT_SUCCESS) {
        return accessResult;
    }

    RIL_ATSndError result =
        _RIL_SendBinaryDataLocked(data, dataLen, atRsp_callBack, userData, timeOut);
    _RIL_ReleaseAccess(false);
    return result;
}

RIL_ATSndError RIL_SendATCmdWithBinaryData(const char* atCmd, uint32_t atCmdLen,
                                           const uint8_t* data, uint32_t dataLen,
                                           Callback_ATResponse atRsp_callBack, void* userData,
                                           uint32_t promptTimeOut, uint32_t dataTimeOut) {
    if (atCmd == NULL || atCmdLen == 0u || (data == NULL && dataLen > 0u)) {
        return RIL_AT_INVALID_PARAM;
    }

    RIL_ATSndError accessResult = _RIL_AcquireAccess();
    if (accessResult != RIL_AT_SUCCESS) {
        return accessResult;
    }

    RIL_ATSndError result =
        _RIL_SendATCmdLocked(atCmd, atCmdLen, NULL, NULL, true, promptTimeOut);
    if (result == RIL_AT_SUCCESS) {
        result = _RIL_SendBinaryDataLocked(data, dataLen, atRsp_callBack, userData, dataTimeOut);
    }

    _RIL_ReleaseAccess(true);
    return result;
}

uint16_t RIL_AT_GetErrCode(void) {
    return rilCtx.error;
}

void RIL_AT_SetErrCode(uint16_t errCode) {
    rilCtx.error = errCode;
}

static int16_t _lineIsError(const char* line, uint32_t len, uint16_t* errCode) {
    int ret = sscanf(line, "+CME ERROR: %hu", errCode);
    if (ret == 1) {
        return 1;
    }
    ret = sscanf(line, "+CMS ERROR: %hu", errCode);
    if (ret == 1) {
        return 1;
    }
    return (len == 5u && strncmp(line, "ERROR", 5) == 0) ? 1 : 0;
}

static bool _lineIsURC(const char* line) {
    if (line == NULL || line[0] != '+') {
        return false;
    }
    for (int16_t i = 0; i < URC_MAX; i++) {
        if (URC_STRINGS[i] != NULL && URC_STRINGS[i][0] == '+' &&
            strstr(line, URC_STRINGS[i]) != NULL) {
            return true;
        }
    }
    return false;
}

static int32_t okRespCallback(char* line, uint32_t len, void* userData) {
    (void) userData;
    if (len == 2u && strncmp(line, "OK", 2) == 0) {
        return RIL_ATRSP_SUCCESS;
    }
    return RIL_ATRSP_CONTINUE;
}

bool RIL_IsModulePowered(void) {
    RIL_ATSndError ret = RIL_SendATCmd("AT", 2, okRespCallback, NULL, 500);
    return ret == RIL_AT_SUCCESS;
}

static bool RIL_ParseURC(char* line, RIL_URCInfo* urcInfo) {
    if (line == NULL || urcInfo == NULL) {
        return false;
    }
    if (!_lineIsURC(line)) {
        return false;
    }

    // Find which URC string appears first in the line (leftmost match)
    int16_t urcIndex = -1;
    const char* head = NULL;
    for (int16_t i = 0; i < URC_MAX; i++) {
        if (URC_STRINGS[i] != NULL) {
            const char* found = strstr(line, URC_STRINGS[i]);
            if (found != NULL && (head == NULL || found < head)) {
                head = found;
                urcIndex = i;
            }
        }
    }
    if (urcIndex < 0) {
        return false;
    }

    urcInfo->urcType = (RIL_URCType) urcIndex;
    urcInfo->paramCount = 0; // Reset parameter count

    char* paramStart = strchr(line, ':'); // Find the start of parameters
    if (!paramStart)
        return true; // No parameters found, exit

    paramStart++; // Move past ':'

    size_t paramLen = strlen(paramStart);
    if (paramLen >= RIL_UTIL_PARAM_MAX_SIZE) {
        paramStart[RIL_UTIL_PARAM_MAX_SIZE - 1u] = '\0';
    }

    // Parse comma-separated parameters in-place without stack allocation
    char* token = paramStart;
    while (token != NULL && *token != '\0' && urcInfo->paramCount < MAX_URC_PARAMS) {
        // Skip leading whitespace
        while (*token == ' ' || *token == '\t') {
            token++;
        }

        // Find end of current parameter (comma or end of string)
        char* end = strchr(token, ',');
        if (end != NULL) {
            *end = '\0';
        }

        // Trim trailing whitespace
        size_t tokenLen = strlen(token);
        while (tokenLen > 0 && (token[tokenLen - 1] == ' ' || token[tokenLen - 1] == '\t')) {
            token[tokenLen - 1] = '\0';
            tokenLen--;
        }

        // Strip surrounding double quotes if present
        if (tokenLen >= 2 && token[0] == '"' && token[tokenLen - 1] == '"') {
            token++;
            tokenLen -= 2;
        }

        // Copy parameter value into URC info (with bounds check)
        RIL_ParamValue* param = &urcInfo->params[urcInfo->paramCount];
        uint8_t copyLen = (tokenLen < sizeof(param->str)) ? (uint8_t) tokenLen
                                                          : (uint8_t) (sizeof(param->str) - 1);
        memcpy(param->str, token, copyLen);
        param->str[copyLen] = '\0';
        param->len = copyLen;
        urcInfo->paramCount++;

        // Advance to next parameter
        token = (end != NULL) ? (end + 1) : NULL;
    }

    return true;
}

static void RIL_PowerRestart(RIL_PowerCommandCallback powerCommandCb) {
    if (powerCommandCb) {
        powerCommandCb(RIL_POWER_COMMAND_RESTART);
    }
}

static void _RIL_Lock(void) {
#if RIL_USE_OS
    if (rilCtx.mutex != NULL) {
        osMutexAcquire(rilCtx.mutex, osWaitForever);
    }
#endif
}

static void _RIL_Unlock(void) {
#if RIL_USE_OS
    if (rilCtx.mutex != NULL) {
        osMutexRelease(rilCtx.mutex);
    }
#endif
}
