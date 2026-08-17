# RIL (Radio Interface Layer) Library

<div align="center">

*A high-level, hardware-agnostic AT command library for Quectel cellular modems on STM32. Designed around the EC200U and compatible with any AT-command modem.*

![C](https://img.shields.io/badge/C-99-555555.svg)
![STM32](https://img.shields.io/badge/STM32-F407-03234B.svg)
![Quectel](https://img.shields.io/badge/Quectel-EC200U-00A651.svg)
![License](https://img.shields.io/badge/License-MIT-blue.svg)

`STM32` · `Quectel EC200U` · `AT Commands` · `MQTT` · `HTTP/HTTPS` · `SMS` · `TCP/UDP`

</div>

---

## Why RIL?

If you've ever wired a 4G module to a microcontroller, you know the pain: raw AT commands, string parsing, URC handling, timeouts, and error codes — all mixed into your application code.

**RIL wraps all of that behind a clean C API.** You don't parse `+CMTI: "SM",3` or build `AT+QHTTPPOST` strings by hand. You call:

```c
RIL_SMS_SendSMS_Text(number, len, LIB_SMS_CHARSET_GSM, msg, msg_len, &ref);
RIL_HTTP_Get(&client, 30);
RIL_MQTT_Publish(&client, 1, "sensors/data", payload, len, QOS_1, false);
```

**The library was designed and tested on the Quectel EC200U** (4G LTE Cat-1), but because Quectel modems share a very similar AT command set, it runs on other Quectel modules (EG915U, EC200A, EC600U, ...) with little or no change. And if you ever need a modem that speaks plain AT — from a SIM800 to a custom device — the underlying `RIL_SendATCmd()` abstraction lets you drive it directly.

---

## Table of Contents

- [Features](#features)
- [Supported Modems](#supported-modems)
- [Repository Structure](#repository-structure)
- [Prerequisites](#prerequisites)
- [Installation](#installation)
- [Quick Start](#quick-start)
- [Examples](#examples)
- [API Reference](#api-reference)
- [Configuration](#configuration)
- [Error Handling](#error-handling)
- [Troubleshooting](#troubleshooting)
- [Contributing](#contributing)
- [License](#license)

---

## Features

### Core Functionality
- **AT Command Interface**: Synchronous blocking AT command execution with `RIL_SendATCmd()`
- **URC Engine**: 40+ built-in Unsolicited Result Code handlers (SMS, calls, network, MQTT, SIM events) parsed into a structured `RIL_URCInfo`
- **Stream Management**: Efficient UART data streaming with DMA/Interrupt support
- **Thread Safety**: Optional mutex protection for RTOS environments (`RIL_USE_OS=1`)
- **Power Management**: Automatic power-cycle and restart with a simple callback interface
- **Logging**: Configurable debug logging (on/off at compile time)
- **Error Handling**: Consistent error codes across all modules, plus AT error extraction (`+CME ERROR` / `+CMS ERROR`)

### Communication Modules
| Module | Description |
|---|---|
| **SMS** | Send/receive text & PDU messages, concatenated SMS, status reports |
| **Network** | GPRS/LTE registration, APN & PDP context, DNS, NTP, signal quality (CSQ + extended LTE) |
| **HTTP/HTTPS** | Full client: GET/POST/PUT, range requests, SSL, Basic Auth, multipart form-data, file transfers |
| **MQTT** | MQTT 3.1/3.1.1 client: connect/subscribe/publish, will message, SSL, multiple topics |
| **Socket** | TCP/UDP sockets with buffer, direct, and transparent access modes |
| **Telephony** | Voice calls: dial, answer, hangup |

### System Features
- **SIM Management**: state, IMSI, CCID
- **System Info**: IMEI, firmware version, manufacturer, model, battery voltage
- **File System**: list, upload, download, open/read/write/seek on modem storage
- **Date/Time**: get/set time, NTP sync, time zone update

---

## Supported Modems

| Modem | Technology | Status |
|---|---|---|
| **EC200U** | 2G/3G/4G LTE Cat-1 | ✅ **Designed & tested** |
| **EG915U** | 2G/3G/4G LTE Cat-1 | ✅ Expected to work (same AT set) |
| **EC200A** | 2G/3G/4G LTE Cat-1 | ✅ Expected to work |
| **EC600U** | 2G/3G/4G LTE Cat-1 | ✅ Expected to work |
| **Any AT-command modem** | — | ⚠️ Via `RIL_SendATCmd()` (see below) |

> **About the EC200U:** this library was originally written for the EC200U module. Because Quectel keeps its AT command interface highly consistent across families, most modules listed above should work out of the box — if a command differs on your module, it's a small, localized fix.

### Using RIL with any AT-command modem

Every higher-level module (SMS, HTTP, MQTT, ...) is built on top of two primitive functions:

```c
RIL_ATSndError RIL_SendATCmd(const char* atCmd, uint32_t atCmdLen,
                             Callback_ATResponse atRsp_callBack, void* userData,
                             uint32_t timeOut);

RIL_ATSndError RIL_SendBinaryData(const uint8_t* data, uint32_t dataLen,
                                  Callback_ATResponse atRsp_callBack, void* userData,
                                  uint32_t timeOut);
```

`RIL_SendATCmd()` handles the entire request/response dance — echo detection, line framing, `OK`/`ERROR`/`+CME ERROR` parsing, timeout — and hands each response line to your callback. This means **any modem that speaks AT can be driven with RIL**, even if you write the module-specific commands yourself:

```c
// Example: a modem-specific command, using the RIL transport layer
RIL_SendATCmd("AT+CSQ", 6, my_signal_handler, &rssi, 1000);
```

The transport layer (UART + streaming) stays identical; only the command strings change.

---

## Repository Structure

```
ril/
├── SourceCode/
│   ├── inc/                    # RIL header files (public API)
│   └── src/                    # RIL source files
├── Libs/
│   ├── Stream/                 # Stream buffer library (vendored)
│   └── UARTStream/             # UART stream library (vendored)
├── Example/
│   └── RIL_Basic/              # STM32F407 + EC200U example project (Keil MDK-ARM)
├── README.md
└── LICENSE
```

**Why a `Libs/` folder?** Previously RIL depended on four separate GitHub repositories (Param, Str, Stream, UARTStream), which made integration painful. Now the only two runtime dependencies — Stream and UARTStream — are **vendored directly into this repository**. The Param and Str libraries are no longer needed at all (replaced with standard C string functions). You copy one folder, done.

---

## Prerequisites

### Hardware
- An STM32 microcontroller (tested on **STM32F407ZGT6**)
- A Quectel cellular modem (EC200U / EG915U / ...)

### Software
- Any C toolchain (tested with **MDK-ARM Keil**)
- STM32 HAL Library
- CMSIS
- Basic understanding of AT commands

### Dependencies
- STM32 HAL Library (your project provides it)
- CMSIS-RTOS2 *(optional — only when `RIL_USE_OS=1`)*
- Stream + UARTStream *(vendored in `Libs/`, no action needed)*
- `log.h` — a minimal logging interface; see [Configuration](#configuration)

---

## Installation

### 1. Get the code

```bash
git clone https://github.com/hamsadev/ril.git
cd ril
```

### 2. Copy into your project

```
YourProject/
├── Libs/            ← copy from ril/Libs/
└── SourceCode/      ← copy from ril/SourceCode/
```

### 3. Add to your build

**Include paths** (compiler settings):

```
SourceCode/inc/
Libs/Stream/
Libs/UARTStream/
```

**Source files** (add to your project):

```
SourceCode/src/*.c
Libs/Stream/*.c
Libs/UARTStream/*.c
```

### 4. Configure UART

| Setting | Value |
|---|---|
| Baud rate | 115200 (default) |
| Data bits | 8 |
| Stop bits | 1 |
| Parity | None |
| Flow control | None |
| Mode | **DMA or Interrupt for both TX and RX** |

> ⚠️ **Polling mode is not supported** — it would block the main thread. The library requires DMA or interrupt mode.

---

## Quick Start

This walks through a complete, minimal integration: initialize RIL, wire up the required callbacks, and run the service loop.

### Step 1 — Required callbacks

RIL needs a few callbacks wired to your hardware. Copy these into your project and adapt the GPIO/UART names to match your CubeMX configuration:

```c
/* Power command callback — RIL calls this to power-cycle the modem.
   Required only if you pass a power callback to RIL_initialize().
   EC200U: PWRKEY low ≥ 500ms to power on/off, RESET low ≥ 150ms to restart. */
static void _RIL_PowerCommandCallback(RIL_PowerCommand powerCmd)
{
  switch (powerCmd)
  {
  case RIL_POWER_COMMAND_ON:
  case RIL_POWER_COMMAND_OFF:
    HAL_GPIO_WritePin(EC_PWR_KEY_GPIO_Port, EC_PWR_KEY_Pin, GPIO_PIN_RESET);
    HAL_Delay(3000);
    HAL_GPIO_WritePin(EC_PWR_KEY_GPIO_Port, EC_PWR_KEY_Pin, GPIO_PIN_SET);
    HAL_Delay(3000);
  case RIL_POWER_COMMAND_RESTART:
    HAL_GPIO_WritePin(EC_RST_GPIO_Port, EC_RST_Pin, GPIO_PIN_RESET);
    HAL_Delay(150);
    HAL_GPIO_WritePin(EC_RST_GPIO_Port, EC_RST_Pin, GPIO_PIN_SET);
    break;
  }
}

/* UART receive-complete interrupt → feed the RIL input stream.
   Call RIL_rxCpltHandle() from HAL_UART_RxCpltCallback(). */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  switch ((uint32_t)huart->Instance)
  {
  case USART1_BASE:
    RIL_rxCpltHandle();
    break;
  }
}

/* UART transmit-complete interrupt → advance the RIL output stream. */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
  switch ((uint32_t)huart->Instance)
  {
  case USART1_BASE:
    RIL_txCpltHandle();
    break;
  }
}
```

> **Note:** `RIL_rxCpltHandle()` / `RIL_txCpltHandle()` must be called from the UART HAL interrupt callbacks — this is how incoming modem data reaches RIL. If your UART is not `USART1`, change the `case` label accordingly.

### Step 2 — Initialize and run

```c
#include "ril.h"
#include "log.h"

// UART handle for modem communication (from CubeMX)
extern UART_HandleTypeDef huart1;

int main(void)
{
    // Standard HAL init (from CubeMX)
    HAL_Init();
    SystemClock_Config();
    MX_USART1_UART_Init();

    // Optional: debug logging on a separate UART
    SerialLog_Init(&huart5);

    // Initialize RIL:
    //   param 1: UART connected to the modem
    //   param 2: URC callback (NULL = ignore unsolicited events)
    //   param 3: power command callback (NULL = no auto power-cycle)
    //   param 4: init result callback (NULL = not needed)
    if (RIL_initialize(&huart1, NULL, _RIL_PowerCommandCallback, NULL) != RIL_AT_SUCCESS)
    {
        logError("RIL initialization failed");
        while (1);
    }

    logInfo("RIL initialized successfully");

    // Main loop
    while (1)
    {
        // Process incoming URCs (non-blocking — call regularly!)
        RIL_ServiceRoutine();

        // Your application code here.
        // NOTE: RIL_SendATCmd() and module APIs are blocking — they wait for
        // the modem's response before returning.
    }
}
```

### Step 3 — Receiving URCs (optional but recommended)

To react to incoming SMS, network changes, MQTT messages, etc., pass a URC callback to `RIL_initialize()`:

```c
#include "ril_urc.h"

void my_urc_callback(RIL_URCInfo* info)
{
    switch (info->urcType)
    {
    case URC_CMTI:   // New SMS: +CMTI: "SM",<index>
        // info->params[0].str = "SM", info->params[1].str = "3"
        logInfo("New SMS at index %s", info->params[1].str);
        break;

    case URC_CREG:   // Network registration: +CREG: <stat>
        logInfo("Network state: %s", info->params[0].str);
        break;

    case URC_QMTRECV: // MQTT message received
        logInfo("MQTT message on topic %s", info->params[2].str);
        break;

    default:
        break;
    }
}

// Pass it during init:
RIL_initialize(&huart1, my_urc_callback, _RIL_PowerCommandCallback, NULL);
```

`RIL_URCInfo` gives you the parsed event type (`urcType`) and up to 8 parameters as strings (`params[].str` + `params[].len`) — no manual string parsing needed.

---

## Examples

A complete, working **STM32F407 + EC200U** example project is included in [`Example/RIL_Basic/`](Example/RIL_Basic/) (Keil MDK-ARM, CubeMX-generated). It shows:

- Full `main.c` with power & UART callbacks (the ones above)
- DMA-based UART configuration for the modem (`usart.c`)
- Debug logging over a second UART

### Send SMS

```c
#include "ril_sms.h"

void send_sms_example(void)
{
    char phone_number[] = "+1234567890";
    char message[] = "Hello from STM32!";

    uint32_t msg_ref;
    int32_t result = RIL_SMS_SendSMS_Text(
        phone_number,
        strlen(phone_number),
        LIB_SMS_CHARSET_GSM,   // GSM 7-bit encoding
        (uint8_t*) message,
        strlen(message),
        &msg_ref
    );

    if (result == RIL_AT_SUCCESS)
    {
        logInfo("SMS sent successfully, ref: %lu", msg_ref);
    }
    else
    {
        logError("SMS send failed: %d", result);
    }
}
```

### HTTP GET

```c
#include "ril_http.h"

void http_get_example(void)
{
    RIL_HTTPClient client;

    // Context ID 1, no SSL
    RIL_HTTP_Init(&client, 1, 0);
    RIL_HTTP_CfgContextId(&client, 1);
    RIL_HTTP_CfgUserAgent(&client, "STM32-RIL/1.0");

    if (RIL_HTTP_SetURL(&client, "http://httpbin.org/get", 30) == RIL_HTTP_OK)
    {
        if (RIL_HTTP_Get(&client, 30) == RIL_HTTP_OK)
        {
            uint8_t buffer[1024];
            uint32_t actual_len;
            if (RIL_HTTP_ReadToBuf(&client, buffer, sizeof(buffer),
                                   &actual_len, 30) == RIL_HTTP_OK)
            {
                logInfo("HTTP Response: %.*s", actual_len, buffer);
            }
        }
    }
}
```

### HTTP POST

```c
#include "ril_http.h"

void http_post_example(void)
{
    RIL_HTTPClient client;

    RIL_HTTP_Init(&client, 1, 0);
    RIL_HTTP_CfgContextId(&client, 1);
    RIL_HTTP_CfgContentType(&client, RIL_HTTP_CONTENT_TYPE_APPLICATION_X_WWW_FORM_URL_ENCODED);

    if (RIL_HTTP_SetURL(&client, "http://httpbin.org/post", 30) == RIL_HTTP_OK)
    {
        const char* post_data = "field1=value1&field2=value2";
        if (RIL_HTTP_Post(&client, post_data, strlen(post_data), 10, 30) == RIL_HTTP_OK)
        {
            uint8_t buffer[1024];
            uint32_t actual_len;
            if (RIL_HTTP_ReadToBuf(&client, buffer, sizeof(buffer), &actual_len, 30) == RIL_HTTP_OK)
            {
                logInfo("POST Response: %.*s", actual_len, buffer);
            }
        }
    }
}
```

### Complete IoT flow (network → HTTP → MQTT)

```c
#include "ril.h"
#include "ril_network.h"
#include "ril_http.h"
#include "ril_mqtt_client.h"

void iot_application(void)
{
    // Initialize RIL
    RIL_initialize(&huart1, NULL, _RIL_PowerCommandCallback, NULL);

    // Configure network and open PDP context
    RIL_NW_SetAPN(1, RIL_NW_ContextType_IPV4, "internet");
    RIL_NW_OpenPDPContext(1);
    // ... wait for network registration (or use the URC callback) ...

    // Send HTTP POST
    RIL_HTTPClient http_client;
    RIL_HTTP_Init(&http_client, 1, 0);
    RIL_HTTP_SetURL(&http_client, "https://api.thingspeak.com/update", 30);
    RIL_HTTP_Post(&http_client, "field1=25.6", 11, 10, 30);

    // Connect to MQTT and publish
    RIL_MQTTClient mqtt_client;
    RIL_MQTT_InitClient(&mqtt_client, "stm32_client", NULL, NULL, 60, true);
    RIL_MQTT_Open(&mqtt_client, "broker.hivemq.com", 1883);
    RIL_MQTT_Connect(&mqtt_client);
    RIL_MQTT_Publish(&mqtt_client, 1, "sensors/data", payload, len, QOS_1, false);
}
```

---

## API Reference

### Understanding AT Commands vs URCs

RIL handles two kinds of modem communication:

#### AT Commands (Synchronous / Blocking)
- **Purpose**: send a command and wait for the modem's response
- **Behavior**: `RIL_SendATCmd()` blocks until a response or timeout
- **Use cases**: send SMS, HTTP requests, configuration
- **Example**: `RIL_SMS_SendSMS_Text()` internally uses blocking AT commands

#### URCs — Unsolicited Result Codes (Asynchronous / Non-blocking)
- **Purpose**: modem-initiated events (incoming SMS, network changes, MQTT messages)
- **Behavior**: processed by `RIL_ServiceRoutine()` without blocking, then delivered to your callback
- **Use cases**: real-time event handling, status monitoring

```c
// Blocking AT command — waits for the modem's response
RIL_ATSndError result = RIL_SMS_SendSMS_Text(number, len, charset, msg, msg_len, &ref);

// Non-blocking URC processing — call regularly in your main loop
RIL_ServiceRoutine();  // detects and dispatches incoming URCs
```

### Core RIL Functions

```c
// Initialization
RIL_ATSndError RIL_initialize(UART_HandleTypeDef* uart,
                              RIL_URCIndicationCallback urcCb,
                              RIL_PowerCommandCallback powerCommandCb,
                              RIL_InitialResultCallback initialResultCb);
RIL_ATSndError RIL_deInitialize(void);
bool  RIL_IsModulePowered(void);

// Service loop — call regularly (e.g. every 50 ms)
void  RIL_ServiceRoutine(void);

// UART interrupt hooks — call from HAL_UART_RxCpltCallback / TxCpltCallback
Stream_Result RIL_rxCpltHandle(void);
Stream_Result RIL_txCpltHandle(void);
Stream_Result RIL_errorHandle(void);

// Low-level AT transport (blocking)
RIL_ATSndError RIL_SendATCmd(const char* atCmd, uint32_t atCmdLen,
                             Callback_ATResponse atRsp_callBack, void* userData,
                             uint32_t timeOut);
RIL_ATSndError RIL_SendATCmdWithPrompt(const char* atCmd, uint32_t atCmdLen,
                                       Callback_ATResponse atRsp_callBack,
                                       void* userData, uint32_t timeOut);
RIL_ATSndError RIL_SendBinaryData(const uint8_t* data, uint32_t dataLen,
                                  Callback_ATResponse atRsp_callBack, void* userData,
                                  uint32_t timeOut);

// Error info
uint16_t RIL_AT_GetErrCode(void);
```

**Note**: `powerCommandCb` and `initialResultCb` may be `NULL`. The power callback is used for automatic power-cycle during initialization (up to 3 retries).

### Module APIs

For detailed API documentation, refer to the header files:

| Module | Header | Highlights |
|---|---|---|
| SMS | `ril_sms.h` | Text/PDU send & receive, concatenated SMS |
| Network | `ril_network.h` | Registration, APN, PDP context, DNS, NTP, signal quality |
| HTTP | `ril_http.h` | GET/POST/PUT, SSL, auth, multipart, file transfer |
| MQTT | `ril_mqtt_client.h` | MQTT 3.1/3.1.1, SSL, will message, multi-subscribe |
| Socket | `ril_socket.h` | TCP/UDP, buffer/direct/transparent modes |
| SIM | `ril_sim.h` | SIM state, IMSI, CCID |
| File | `ril_file.h` | Modem file system: upload/download/list/open |
| System | `ril_system.h` | IMEI, firmware version, power off |
| Telephony | `ril_telephony.h` | Voice calls |
| Date/Time | `ril_dateTime.h` | Time, time zone, NTP sync |

---

## Configuration

### Compile-time Configuration

All options live in `ril.h`:

```c
// Logging
#define RIL_LOG_ENABLE 1        // Enable debug logging (0 = disabled)

// Buffer sizes
#define RIL_RX_STREAM_SIZE 512  // Receive buffer size
#define RIL_TX_STREAM_SIZE 512  // Transmit buffer size

// RTOS support
#define RIL_USE_OS 1            // Enable thread safety (needs CMSIS-RTOS2)
```

### Logging

RIL uses a small set of log macros (`logTrace`, `logInfo`, `logWarn`, `logError`). If you don't have a logging implementation, simply keep `RIL_LOG_ENABLE 0` — all log calls compile out to nothing.

### Thread Safety

With `RIL_USE_OS=1`, RIL serializes AT commands and URC processing with a mutex (CMSIS-RTOS2). Initialize the RTOS kernel before calling `RIL_initialize()`.

---

## Error Handling

### Error Codes

```c
typedef enum {
    RIL_AT_SUCCESS = 0,        // Operation successful
    RIL_AT_FAILED = -1,        // Operation failed
    RIL_AT_TIMEOUT = -2,       // Operation timeout
    RIL_AT_BUSY = -3,          // System busy
    RIL_AT_INVALID_PARAM = -4, // Invalid parameters
    RIL_AT_UNINITIALIZED = -5  // RIL not initialized
} RIL_ATSndError;
```

When a command fails, the modem's specific error code (e.g. from `+CME ERROR: <code>`) is captured and can be read with `RIL_AT_GetErrCode()`.

### Recommended Pattern

```c
RIL_ATSndError result = RIL_SMS_SendSMS_Text(number, len, charset, msg, msg_len, &ref);

switch (result) {
    case RIL_AT_SUCCESS:
        logInfo("SMS sent successfully");
        break;
    case RIL_AT_TIMEOUT:
        logWarn("SMS send timeout, retrying...");
        // Implement retry logic
        break;
    case RIL_AT_FAILED:
        logError("SMS send failed, error code: %d", RIL_AT_GetErrCode());
        break;
    default:
        logError("Unexpected error: %d", result);
        break;
}
```

---

## Troubleshooting

### Common Issues

1. **RIL initialization fails**
   - Check UART configuration (baud, DMA/IT mode)
   - Verify modem power supply
   - Ensure the power callback properly drives PWRKEY (≥ 500 ms low pulse)
   - Check if the modem answers `AT` using `RIL_IsModulePowered()`

2. **Network registration issues**
   - Check SIM card insertion
   - Verify APN settings
   - Check signal strength

3. **HTTP/HTTPS failures**
   - Ensure the PDP context is active before HTTP calls
   - Check SSL configuration
   - Verify URL format

4. **MQTT connection issues**
   - Check broker address and port
   - Verify client credentials
   - Check network connectivity

### Debug Tips

1. Enable logging (`RIL_LOG_ENABLE 1`) to see detailed operation traces
2. Test commands directly with a terminal before using them from code
3. Check signal quality before data operations
4. Monitor power supply stability — EC200U draws significant current peaks

---

## Contributing

Contributions are welcome! Please:

1. Fork the repository
2. Create a feature branch
3. Make your changes with proper documentation
4. Test thoroughly (ideally on real hardware)
5. Submit a pull request

---

## License

This project is licensed under the **MIT License** — see the [LICENSE](LICENSE) file for details.
