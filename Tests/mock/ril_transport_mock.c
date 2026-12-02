#include "ril_transport_mock.h"
#include <string.h>

static uint32_t _rxPeekAt(const RIL_MockTransport* m, uint32_t offset) {
    return m->rxBuf[(m->rxTail + offset) % RIL_MOCK_RX_BUF_SIZE];
}

static uint8_t _rxPopByte(RIL_MockTransport* m) {
    uint8_t b = m->rxBuf[m->rxTail];
    m->rxTail = (m->rxTail + 1u) % RIL_MOCK_RX_BUF_SIZE;
    m->rxCount--;
    return b;
}

static int32_t _mockWrite(const uint8_t* data, uint32_t len, void* ctx) {
    RIL_MockTransport* m = (RIL_MockTransport*) ctx;
    if (data == NULL && len > 0u) {
        return -1;
    }
    uint32_t space = RIL_MOCK_TX_BUF_SIZE - 1u - m->txLen;
    uint32_t copyLen = (len < space) ? len : space;
    if (copyLen > 0u) {
        memcpy(m->txBuf + m->txLen, data, copyLen);
        m->txLen += copyLen;
        m->txBuf[m->txLen] = '\0';
    }
    if (m->autoEcho && len > 0u) {
        RIL_Mock_PushRxBytes(m, data, len);
    }
    if (m->onTx != NULL && len > 0u) {
        m->onTx((const char*) data, len, m, m->onTxUserData);
    }
    return 0;
}

static int32_t _mockFlush(void* ctx) {
    (void) ctx;
    return 0;
}

static uint32_t _mockAvailable(void* ctx) {
    RIL_MockTransport* m = (RIL_MockTransport*) ctx;
    return m->rxCount;
}

static int32_t _mockReadBytes(uint8_t* buf, uint32_t len, void* ctx) {
    RIL_MockTransport* m = (RIL_MockTransport*) ctx;
    if (m->rxCount < len) {
        return -1;
    }
    for (uint32_t i = 0; i < len; i++) {
        buf[i] = _rxPopByte(m);
    }
    return 0;
}

static uint32_t _mockReadUntilChar(uint8_t ch, uint8_t* buf, uint32_t maxLen, void* ctx) {
    RIL_MockTransport* m = (RIL_MockTransport*) ctx;
    for (uint32_t i = 0; i < m->rxCount; i++) {
        if ((uint8_t) _rxPeekAt(m, i) == ch) {
            uint32_t total = i + 1u;
            uint32_t take = (total < maxLen) ? total : maxLen;
            for (uint32_t j = 0; j < take; j++) {
                buf[j] = _rxPopByte(m);
            }
            return take;
        }
    }
    return 0;
}

static uint32_t _mockReadUntilPattern(const uint8_t* pat, uint32_t patLen, uint8_t* buf,
                                      uint32_t maxLen, void* ctx) {
    RIL_MockTransport* m = (RIL_MockTransport*) ctx;
    if (patLen == 0u || m->rxCount < patLen) {
        return 0;
    }
    for (uint32_t i = 0; i <= (m->rxCount - patLen); i++) {
        bool match = true;
        for (uint32_t k = 0; k < patLen; k++) {
            if ((uint8_t) _rxPeekAt(m, i + k) != pat[k]) {
                match = false;
                break;
            }
        }
        if (match) {
            uint32_t total = i + patLen;
            uint32_t take = (total < maxLen) ? total : maxLen;
            for (uint32_t j = 0; j < take; j++) {
                buf[j] = _rxPopByte(m);
            }
            return take;
        }
    }
    return 0;
}

static uint32_t _mockTxSpace(void* ctx) {
    RIL_MockTransport* m = (RIL_MockTransport*) ctx;
    return m->txSpaceLimit;
}

static uint32_t _mockTxPending(void* ctx) {
    (void) ctx;
    return 0;
}

static uint32_t _mockGetTickMs(void* ctx) {
    RIL_MockTransport* m = (RIL_MockTransport*) ctx;
    return m->tickMs;
}

static void _mockDelayMs(uint32_t ms, void* ctx) {
    RIL_MockTransport* m = (RIL_MockTransport*) ctx;
    m->tickMs += ms;
}

void RIL_Mock_Init(RIL_MockTransport* mock) {
    RIL_Mock_Reset(mock);
}

void RIL_Mock_Reset(RIL_MockTransport* mock) {
    memset(mock, 0, sizeof(*mock));
    mock->txSpaceLimit = 256;
    mock->transport.write = _mockWrite;
    mock->transport.flush = _mockFlush;
    mock->transport.available = _mockAvailable;
    mock->transport.readBytes = _mockReadBytes;
    mock->transport.readUntilChar = _mockReadUntilChar;
    mock->transport.readUntilPattern = _mockReadUntilPattern;
    mock->transport.txSpace = _mockTxSpace;
    mock->transport.txPending = _mockTxPending;
    mock->transport.getTickMs = _mockGetTickMs;
    mock->transport.delayMs = _mockDelayMs;
    mock->transport.ctx = mock;
}

void RIL_Mock_PushRxBytes(RIL_MockTransport* mock, const void* data, uint32_t len) {
    const uint8_t* bytes = (const uint8_t*) data;
    for (uint32_t i = 0; i < len; i++) {
        if (mock->rxCount >= RIL_MOCK_RX_BUF_SIZE) {
            break;
        }
        mock->rxBuf[mock->rxHead] = bytes[i];
        mock->rxHead = (mock->rxHead + 1u) % RIL_MOCK_RX_BUF_SIZE;
        mock->rxCount++;
    }
}

void RIL_Mock_PushRxString(RIL_MockTransport* mock, const char* str) {
    if (str != NULL) {
        RIL_Mock_PushRxBytes(mock, str, (uint32_t) strlen(str));
    }
}

void RIL_Mock_SetOnTx(RIL_MockTransport* mock, RIL_MockOnTxCallback cb, void* userData) {
    mock->onTx = cb;
    mock->onTxUserData = userData;
}

const char* RIL_Mock_GetTxLog(const RIL_MockTransport* mock) {
    return mock->txBuf;
}

void RIL_Mock_ClearTxLog(RIL_MockTransport* mock) {
    mock->txLen = 0;
    mock->txBuf[0] = '\0';
}
