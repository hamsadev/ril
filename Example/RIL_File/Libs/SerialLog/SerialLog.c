#include "SerialLog.h"

#define SERIALLOG_CRIT_ENTER() uint32_t _sl_primask = __get_PRIMASK(); __disable_irq()
#define SERIALLOG_CRIT_EXIT()  __set_PRIMASK(_sl_primask)
#define SERIALLOG_ISR_LINE_MAX (128u)

typedef struct {
    UARTStream dbg;
    uint8_t rxBuffer[UART_STREAM_BUFFER_RX_SIZE];
    uint8_t txBuffer[UART_STREAM_BUFFER_TX_SIZE];
    char DBG_BUFFER[UART_STREAM_LINE_MAX_LEN];
    char ISR_BUFFER[SERIALLOG_ISR_LINE_MAX];
    UART_HandleTypeDef* _huart;
    uint8_t initalized : 1;
} SerialLog;

static SerialLog serialLog;

void SerialLog_Init(UART_HandleTypeDef* huart) {
    serialLog.initalized = 1;
    serialLog._huart = huart;
    UARTStream_init(&serialLog.dbg, huart, serialLog.rxBuffer, UART_STREAM_BUFFER_RX_SIZE,
                    serialLog.txBuffer, UART_STREAM_BUFFER_TX_SIZE);
    IStream_receive(&serialLog.dbg.Input);
}

void SerialLog_RxCpltCallback(void) {
    UARTStream_rxHandle(&serialLog.dbg);
}

void SerialLog_TxCpltCallback(void) {
    UARTStream_txHandle(&serialLog.dbg);
}

void SerialLog_ErrorCallback(void) {
    UARTStream_errorHandle(&serialLog.dbg);
}

void SerialLog_Routine(void) {
    if (!serialLog.initalized) {
        return;
    }

    SERIALLOG_CRIT_ENTER();
    OStream_flush(&serialLog.dbg.Output);
    SERIALLOG_CRIT_EXIT();
}

void SerialLog_ForceFlush(void) {
    if (!serialLog.initalized) {
        return;
    }

    uint32_t start = HAL_GetTick();
    while ((HAL_GetTick() - start) < 200u) {
        SERIALLOG_CRIT_ENTER();
        Stream_LenType pending = OStream_pendingBytes(&serialLog.dbg.Output);
        if (pending > 0) {
            OStream_flush(&serialLog.dbg.Output);
        }
        SERIALLOG_CRIT_EXIT();
        if (pending == 0) {
            break;
        }
    }
}

static void _SerialLog_WriteOutput(const char* buf, uint32_t len) {
    SERIALLOG_CRIT_ENTER();
    if (OStream_space(&serialLog.dbg.Output) >= (Stream_LenType) len) {
        OStream_writeBytes(&serialLog.dbg.Output, (uint8_t*) buf, (Stream_LenType) len);
    }
    OStream_flush(&serialLog.dbg.Output);
    SERIALLOG_CRIT_EXIT();
}

void SerialLog_print(const char* format, ...) {
    if (!serialLog.initalized) {
        return;
    }

    va_list args;
    va_start(args, format);

    if (__get_IPSR() != 0u) {
        SERIALLOG_CRIT_ENTER();
        int ret = vsnprintf(serialLog.ISR_BUFFER, sizeof(serialLog.ISR_BUFFER), format, args);
        va_end(args);
        if (ret > 0) {
            uint32_t len = (ret >= (int) sizeof(serialLog.ISR_BUFFER))
                               ? (sizeof(serialLog.ISR_BUFFER) - 1u)
                               : (uint32_t) ret;
            if (OStream_space(&serialLog.dbg.Output) >= (Stream_LenType) len) {
                OStream_writeBytes(&serialLog.dbg.Output, (uint8_t*) serialLog.ISR_BUFFER,
                                   (Stream_LenType) len);
            }
            OStream_flush(&serialLog.dbg.Output);
        }
        SERIALLOG_CRIT_EXIT();
        return;
    }

    int ret = vsnprintf(serialLog.DBG_BUFFER, sizeof(serialLog.DBG_BUFFER), format, args);
    va_end(args);

    if (ret <= 0) {
        return;
    }
    uint32_t len = (ret >= (int) sizeof(serialLog.DBG_BUFFER))
                       ? (sizeof(serialLog.DBG_BUFFER) - 1u)
                       : (uint32_t) ret;

    /* In thread context, wait briefly if TX ring buffer is temporarily full */
    uint32_t start = HAL_GetTick();
    while ((HAL_GetTick() - start) < 50u) {
        SERIALLOG_CRIT_ENTER();
        Stream_LenType space = OStream_space(&serialLog.dbg.Output);
        if (space < (Stream_LenType) len) {
            OStream_flush(&serialLog.dbg.Output);
        }
        SERIALLOG_CRIT_EXIT();
        if (space >= (Stream_LenType) len) {
            break;
        }
    }

    _SerialLog_WriteOutput(serialLog.DBG_BUFFER, len);
}
