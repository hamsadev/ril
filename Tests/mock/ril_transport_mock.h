#ifndef _RIL_TRANSPORT_MOCK_H_
#define _RIL_TRANSPORT_MOCK_H_

#include "ril_transport.h"
#include <stdbool.h>
#include <stdint.h>

#define RIL_MOCK_RX_BUF_SIZE 8192
#define RIL_MOCK_TX_BUF_SIZE 8192

typedef struct RIL_MockTransport RIL_MockTransport;

typedef void (*RIL_MockOnTxCallback)(const char* txChunk, uint32_t len, RIL_MockTransport* mock,
                                     void* userData);

struct RIL_MockTransport {
    uint8_t rxBuf[RIL_MOCK_RX_BUF_SIZE];
    uint32_t rxHead;
    uint32_t rxTail;
    uint32_t rxCount;

    char txBuf[RIL_MOCK_TX_BUF_SIZE];
    uint32_t txLen;

    uint32_t tickMs;
    uint32_t txSpaceLimit;
    bool autoEcho;

    RIL_MockOnTxCallback onTx;
    void* onTxUserData;

    RIL_Transport transport;
};

void RIL_Mock_Init(RIL_MockTransport* mock);
void RIL_Mock_Reset(RIL_MockTransport* mock);
void RIL_Mock_PushRxBytes(RIL_MockTransport* mock, const void* data, uint32_t len);
void RIL_Mock_PushRxString(RIL_MockTransport* mock, const char* str);
void RIL_Mock_SetOnTx(RIL_MockTransport* mock, RIL_MockOnTxCallback cb, void* userData);
const char* RIL_Mock_GetTxLog(const RIL_MockTransport* mock);
void RIL_Mock_ClearTxLog(RIL_MockTransport* mock);

#endif // _RIL_TRANSPORT_MOCK_H_
