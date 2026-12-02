/**
 * @file ril_transport_uartstream.c
 * @brief Default STM32 UARTStream + HAL/CMSIS-RTOS2 transport backend for RIL.
 */

#include "ril.h"

#if RIL_TRANSPORT_UARTSTREAM

#include "UARTStream.h"
#if RIL_USE_OS
#include "cmsis_os2.h"
#endif

#if defined(__ARM_ARCH) || defined(__CORTEX_M)
#define RIL_UART_CRIT_ENTER() uint32_t _ril_primask = __get_PRIMASK(); __disable_irq()
#define RIL_UART_CRIT_EXIT()  __set_PRIMASK(_ril_primask)
#else
#define RIL_UART_CRIT_ENTER() do { } while (0)
#define RIL_UART_CRIT_EXIT()  do { } while (0)
#endif

typedef struct {
    UARTStream stream;
    uint8_t rxBuff[RIL_RX_STREAM_SIZE];
    uint8_t txBuff[RIL_TX_STREAM_SIZE];
} RIL_UARTStreamCtx;

static RIL_UARTStreamCtx s_uartCtx;

static int32_t _uartWrite(const uint8_t* data, uint32_t len, void* ctx) {
    RIL_UARTStreamCtx* u = (RIL_UARTStreamCtx*) ctx;
    RIL_UART_CRIT_ENTER();
    Stream_Result res = OStream_writeBytes(&u->stream.Output, (uint8_t*) data, len);
    RIL_UART_CRIT_EXIT();
    return (res == Stream_Ok) ? 0 : -(int32_t) res;
}

static int32_t _uartFlush(void* ctx) {
    RIL_UARTStreamCtx* u = (RIL_UARTStreamCtx*) ctx;
    RIL_UART_CRIT_ENTER();
    Stream_Result res = OStream_flush(&u->stream.Output);
    RIL_UART_CRIT_EXIT();
    if (res == Stream_Ok) {
        return 0;
    }
    if (res == Stream_InTransmit) {
        return 1;
    }
    return -(int32_t) res;
}

static uint32_t _uartAvailable(void* ctx) {
    RIL_UARTStreamCtx* u = (RIL_UARTStreamCtx*) ctx;
    RIL_UART_CRIT_ENTER();
    uint32_t avail = (uint32_t) IStream_available(&u->stream.Input);
    RIL_UART_CRIT_EXIT();
    return avail;
}

static int32_t _uartReadBytes(uint8_t* buf, uint32_t len, void* ctx) {
    RIL_UARTStreamCtx* u = (RIL_UARTStreamCtx*) ctx;
    RIL_UART_CRIT_ENTER();
    Stream_Result res = IStream_readBytes(&u->stream.Input, buf, (Stream_LenType) len);
    RIL_UART_CRIT_EXIT();
    return (res == Stream_Ok) ? 0 : -(int32_t) res;
}

static uint32_t _uartReadUntilChar(uint8_t ch, uint8_t* buf, uint32_t maxLen, void* ctx) {
    RIL_UARTStreamCtx* u = (RIL_UARTStreamCtx*) ctx;
    RIL_UART_CRIT_ENTER();
    uint32_t n = (uint32_t) IStream_readBytesUntil(&u->stream.Input, ch, buf,
                                                   (Stream_LenType) maxLen);
    RIL_UART_CRIT_EXIT();
    return n;
}

static uint32_t _uartReadUntilPattern(const uint8_t* pat, uint32_t patLen, uint8_t* buf,
                                      uint32_t maxLen, void* ctx) {
    RIL_UARTStreamCtx* u = (RIL_UARTStreamCtx*) ctx;
    RIL_UART_CRIT_ENTER();
    uint32_t n = (uint32_t) IStream_readBytesUntilPattern(&u->stream.Input, (uint8_t*) pat,
                                                          (Stream_LenType) patLen, buf,
                                                          (Stream_LenType) maxLen);
    RIL_UART_CRIT_EXIT();
    return n;
}

static uint32_t _uartTxSpace(void* ctx) {
    RIL_UARTStreamCtx* u = (RIL_UARTStreamCtx*) ctx;
    RIL_UART_CRIT_ENTER();
    uint32_t space = (uint32_t) OStream_space(&u->stream.Output);
    RIL_UART_CRIT_EXIT();
    return space;
}

static uint32_t _uartTxPending(void* ctx) {
    RIL_UARTStreamCtx* u = (RIL_UARTStreamCtx*) ctx;
    RIL_UART_CRIT_ENTER();
    uint32_t pending = (uint32_t) OStream_pendingBytes(&u->stream.Output);
    RIL_UART_CRIT_EXIT();
    return pending;
}

static uint32_t _uartGetTickMs(void* ctx) {
    (void) ctx;
#if RIL_USE_OS
    return osKernelGetTickCount();
#else
    return HAL_GetTick();
#endif
}

static void _uartDelayMs(uint32_t ms, void* ctx) {
    (void) ctx;
#if RIL_USE_OS
    osDelay(ms);
#else
    HAL_Delay(ms);
#endif
}

static const RIL_Transport s_uartTransport = {
    .write = _uartWrite,
    .flush = _uartFlush,
    .available = _uartAvailable,
    .readBytes = _uartReadBytes,
    .readUntilChar = _uartReadUntilChar,
    .readUntilPattern = _uartReadUntilPattern,
    .txSpace = _uartTxSpace,
    .txPending = _uartTxPending,
    .getTickMs = _uartGetTickMs,
    .delayMs = _uartDelayMs,
    .ctx = &s_uartCtx,
};

RIL_ATSndError RIL_initialize(UART_HandleTypeDef* uart, RIL_URCIndicationCallback urcCb,
                              RIL_PowerCommandCallback powerCommandCb,
                              RIL_InitialResultCallback initialResultCb) {
    UARTStream_init(&s_uartCtx.stream, uart, s_uartCtx.rxBuff, RIL_RX_STREAM_SIZE,
                    s_uartCtx.txBuff, RIL_TX_STREAM_SIZE);
    IStream_receive(&s_uartCtx.stream.Input);

    return RIL_initializeWithTransport(&s_uartTransport, urcCb, powerCommandCb, initialResultCb);
}

Stream_Result RIL_rxCpltHandle(void) {
    UARTStream_rxHandle(&s_uartCtx.stream);
    return Stream_Ok;
}

Stream_Result RIL_txCpltHandle(void) {
    UARTStream_txHandle(&s_uartCtx.stream);
    return Stream_Ok;
}

Stream_Result RIL_errorHandle(void) {
    UARTStream_errorHandle(&s_uartCtx.stream);
    return Stream_Ok;
}

#endif // RIL_TRANSPORT_UARTSTREAM
