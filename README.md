# RIL (Radio Interface Layer)

A C99/C11 AT-command and cellular protocol library for STM32 microcontrollers and Quectel (`EC200U`, `EG915U`, `EC200A`, `EC600U`) or MeiG Smart (`SLM320`) modems. Hardware I/O and timing are isolated behind [`RIL_Transport`](SourceCode/inc/ril_transport.h), so the library can also be ported to other MCUs or compiled on a PC.

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

[Integration](#integration) · [Quick Start](#quick-start) · [Usage Examples](#usage-examples) · [Configuration](#configuration-ril_configh) · [API Overview](#api-overview) · [Porting](#architecture--porting-ril_transport) · [Examples](#examples)

---

```c
/* Initialize RIL over UART, open PDP data context, and perform an HTTP GET */
RIL_initialize(&huart1, on_urc, NULL, NULL);

RIL_NW_SetAPNEx(1, RIL_NW_AAuthType_None, RIL_NW_ContextType_IPV4,
                (char *)"internet", NULL, NULL);
RIL_NW_OpenPDPContext(1);

RIL_HTTPClient http;
RIL_HTTP_Init(&http, 1, 0);
RIL_HTTP_CfgContextId(&http, 1);
RIL_HTTP_SetURL(&http, "http://httpbin.org/get", 30);
if (RIL_HTTP_Get(&http, 30) == RIL_HTTP_OK) {
    RIL_HTTP_ReadToBuf(&http, rxBuf, sizeof(rxBuf) - 1u, &len, 30);
}
RIL_HTTP_Stop(&http);
```

## Overview

- **Protocol modules:** System, Network, SIM, SMS (Text & PDU), HTTP/HTTPS, MQTT, File (UFS), TCP/UDP Socket, Telephony, and Date/Time.
- **Static memory in core and SMS:** Core AT/URC handling and SMS encoding/decoding use bounded static or caller-provided buffers with no `malloc`/`free`.
- **URC handling during AT commands:** Unsolicited lines arriving while an AT command is in flight are buffered in a circular byte-ring (`RIL_URC_RING_SIZE`) and dispatched from `RIL_ServiceRoutine()`.
- **Bare-metal and RTOS:** Runs bare-metal by default (`RIL_USE_OS=0`) or with CMSIS-RTOS v2 recursive mutex locking (`RIL_USE_OS=1`).
- **Transport abstraction:** Ships with an STM32 HAL `UARTStream` (DMA/IT) backend and works with custom drivers or host mocks via `RIL_Transport`.

## Supported Modems

| Modem | Manufacturer | Technology | Notes |
|---|---|---|---|
| **EC200U** | Quectel | LTE Cat-1 / 2G / 3G | Primary target; tested on hardware with all 9 examples |
| **SLM320** | MeiG Smart | LTE Cat-1 | Compatible (shared AT command set; not tested on hardware in this repo) |
| **EG915U / EC200A / EC600U** | Quectel | LTE Cat-1 | Compatible AT command set |
| **Other AT modems** | Generic | — | Core AT/URC and binary transfer via `RIL_SendATCmd()` / `RIL_SendBinaryData()` |

> Most Quectel LTE Cat-1 modules and the MeiG Smart SLM320 share the same core AT command set for network, HTTP, MQTT, SMS, and sockets. If a specific command differs on your modem variant, it can be adjusted in the relevant module or issued directly with `RIL_SendATCmd()`.

## Repository Layout

```text
ril/
├── CMakeLists.txt          # CMake target: ril (alias: ril::ril)
├── SourceCode/
│   ├── inc/                # Public headers (ril.h, ril_config_defaults.h, module headers)
│   └── src/                # Core AT/URC engine, UARTStream transport, protocol modules
├── Libs/                   # Vendored Stream and STM32 HAL UARTStream libraries
├── Example/                # 9 STM32F407 + EC200U example projects (CubeMX, Keil, CMake)
└── Tests/                  # Unity + CTest suite with mock UART transport
```

---

## Integration

### Option 1: CMake (`add_subdirectory` / `FetchContent`)

Root [`CMakeLists.txt`](CMakeLists.txt) exports `ril` (`ril::ril`):

```cmake
set(RIL_USE_OS OFF CACHE BOOL "" FORCE)
set(RIL_LOG_ENABLE ON CACHE BOOL "" FORCE)
set(RIL_TRANSPORT_UARTSTREAM ON CACHE BOOL "" FORCE)
set(RIL_HAL_TARGET stm32cubemx CACHE STRING "" FORCE)
set(RIL_USER_CONFIG_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Core/Inc CACHE PATH "" FORCE)

add_subdirectory(path/to/ril ril_build)
target_link_libraries(my_firmware PRIVATE ril::ril)
```

<details>
<summary>CMake options reference</summary>

| Option | Default | Description |
|---|---|---|
| `RIL_USE_OS` | `OFF` | Enable CMSIS-RTOS v2 mutex and `osKernelGetTickCount` / `osDelay` |
| `RIL_LOG_ENABLE` | `OFF` | Enable RIL logging (`log.h` or custom `RIL_LOG_*` macros) |
| `RIL_TRANSPORT_UARTSTREAM` | `ON` | Compile STM32 `UARTStream` backend (`Libs/Stream` + `Libs/UARTStream`) |
| `RIL_BUILD_TESTS` | `OFF` | Build the PC test suite under `Tests/` |
| `RIL_USER_CONFIG_DIR` | `""` | Directory containing user `ril_config.h` |
| `RIL_HAL_TARGET` | `""` | CMake target providing STM32 HAL headers (`main.h`); auto-detects `stm32cubemx` |

</details>

### Option 2: STM32CubeMX / Keil MDK-ARM / IAR / STM32CubeIDE

1. Copy `SourceCode/` and `Libs/` into your project.
2. Add include paths: `SourceCode/inc`, `Libs/Stream`, `Libs/UARTStream`.
3. Add source files to your build: `SourceCode/src/*.c`, `Libs/Stream/*.c`, `Libs/UARTStream/*.c`.
4. Optionally place `ril_config.h` on your include path (e.g., `Core/Inc/ril_config.h`) or pass `-DRIL_...` preprocessor definitions.

---

## Quick Start

### Hardware & UART Requirements

- **UART mode:** `115200 8N1`, hardware flow control disabled (`None`), with **DMA (recommended) or Interrupts enabled for both RX and TX** and the UART global NVIC interrupt enabled. Polling mode is not supported.
- **Power supply:** Cellular RF bursts draw > 2 A peaks; size the modem regulator and bulk capacitance accordingly.
- **Power / Reset pins (optional):** If your modem stays powered on without MCU power control, pass `NULL` as `powerCommandCb` to `RIL_initialize()`. RIL skips power-restart cycling and `RIL_POWER_RESTART_DELAY_MS`. If the MCU drives `PWRKEY`/`RESET`, provide a power callback and set `RIL_POWER_RESTART_DELAY_MS` in `ril_config.h` (the EC200U examples use `13000u`).

### 1. Wire UART Callbacks

Add these interrupt hooks for your modem UART (e.g., `USART1`). Implement `on_modem_power` only if your MCU controls `PWRKEY`/`RESET`:

```c
#include "ril.h"

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1) { RIL_rxCpltHandle(); }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1) { RIL_txCpltHandle(); }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1) { RIL_errorHandle(); }
}

/* Optional: omit if modem is always on and pass NULL to RIL_initialize() */
static void on_modem_power(RIL_PowerCommand cmd)
{
  switch (cmd)
  {
  case RIL_POWER_COMMAND_ON:
  case RIL_POWER_COMMAND_OFF:
    HAL_GPIO_WritePin(EC_PWR_KEY_GPIO_Port, EC_PWR_KEY_Pin, GPIO_PIN_RESET);
    HAL_Delay(3000);
    HAL_GPIO_WritePin(EC_PWR_KEY_GPIO_Port, EC_PWR_KEY_Pin, GPIO_PIN_SET);
    break;
  case RIL_POWER_COMMAND_RESTART:
    HAL_GPIO_WritePin(EC_RST_GPIO_Port, EC_RST_Pin, GPIO_PIN_RESET);
    HAL_Delay(150);
    HAL_GPIO_WritePin(EC_RST_GPIO_Port, EC_RST_Pin, GPIO_PIN_SET);
    break;
  }
}
```

### 2. Initialize & Run `RIL_ServiceRoutine()`

```c
#include "ril.h"
#include "ril_system.h"

static void on_urc(RIL_URCInfo *info)
{
  switch (info->urcType)
  {
  case URC_CMTI:
    /* +CMTI: "<storage>",<index> -> info->params[0].str, info->params[1].str */
    break;
  case URC_CREG:
  case URC_CEREG:
    /* Network registration status changed */
    break;
  case URC_QMTRECV:
    /* Incoming MQTT message */
    break;
  default:
    break;
  }
}
```

**Bare-metal (`RIL_USE_OS=0`, default):**

```c
int main(void)
{
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();
  MX_DMA_Init();
  MX_USART1_UART_Init();

  /* Pass on_modem_power instead of NULL if MCU controls PWRKEY/RESET */
  if (RIL_initialize(&huart1, on_urc, NULL, NULL) != RIL_AT_SUCCESS)
  {
    Error_Handler();
  }

  char imei[32] = {0};
  RIL_SYS_GetIMEI(imei);

  while (1)
  {
    RIL_ServiceRoutine();
    HAL_Delay(20);
  }
}
```

**CMSIS-RTOS v2 / FreeRTOS (`RIL_USE_OS=1`):**

With `RIL_USE_OS=1`, AT transactions and URC queue access are guarded by a recursive CMSIS-RTOS v2 mutex, allowing application tasks to call `RIL_*` APIs safely while a dedicated task services URCs. Because the OS transport uses `osDelay()` and `osKernelGetTickCount()`, call `RIL_initialize()` after `osKernelStart()` (from inside a task):

```c
void RilServiceTask(void *argument)
{
  (void)argument;

  if (RIL_initialize(&huart1, on_urc, NULL, NULL) != RIL_AT_SUCCESS)
  {
    Error_Handler();
  }

  for (;;)
  {
    RIL_ServiceRoutine();
    osDelay(20);
  }
}
```

---

## Usage Examples

### Cellular Data + HTTP GET

```c
#include "ril_sim.h"
#include "ril_network.h"
#include "ril_http.h"

bool fetch_http_get(const char *apn, uint8_t *rxBuf, uint32_t rxBufSize, uint32_t *outLen)
{
  Enum_SIMState sim = SIM_STAT_UNSPECIFIED;
  RIL_NW_State gprs = RIL_NW_State_Unknown;

  if (RIL_SIM_GetSimState(&sim) != RIL_AT_SUCCESS || sim != SIM_STAT_READY)
    return false;

  if (RIL_NW_GetGPRSState(&gprs) != RIL_AT_SUCCESS ||
      (gprs != RIL_NW_State_Registered && gprs != RIL_NW_State_RegisteredRoaming))
    return false;

  if (RIL_NW_SetAPNEx(1, RIL_NW_AAuthType_None, RIL_NW_ContextType_IPV4,
                      (char *)apn, NULL, NULL) != RIL_AT_SUCCESS ||
      RIL_NW_OpenPDPContext(1) != RIL_AT_SUCCESS)
    return false;

  RIL_HTTPClient http;
  RIL_HTTP_Init(&http, 1, 0); /* PDP cid=1, sslctx=0 (HTTP) */
  RIL_HTTP_CfgContextId(&http, 1);
  RIL_HTTP_CfgSSL(&http, 0);
  RIL_HTTP_CfgRspHeader(&http, false);

  bool ok = false;
  if (RIL_HTTP_SetURL(&http, "http://httpbin.org/get", 30) == RIL_HTTP_OK &&
      RIL_HTTP_Get(&http, 30) == RIL_HTTP_OK)
  {
    if (RIL_HTTP_ReadToBuf(&http, rxBuf, rxBufSize - 1u, outLen, 30) == RIL_HTTP_OK)
    {
      rxBuf[*outLen] = '\0';
      ok = true;
    }
  }
  RIL_HTTP_Stop(&http);
  return ok;
}
```

### MQTT Connect, Subscribe & Publish

```c
#include "ril_mqtt_client.h"

bool mqtt_publish_example(void)
{
  RIL_MQTTClient mqtt;
  const char *payload = "{\"temp\":24.5}";

  if (RIL_MQTT_InitClient(&mqtt, "stm32-node-1", NULL, NULL, 60, true) != RIL_MQTT_ERR_OK)
    return false;

  RIL_MQTT_ConfigVersion(&mqtt, MQTT_VERSION_3_1_1);
  RIL_MQTT_ConfigReceiveMode(&mqtt, MQTT_RECV_MODE_URC, 1);

  if (RIL_MQTT_Open(&mqtt, "broker.hivemq.com", 1883) != RIL_MQTT_ERR_OK ||
      RIL_MQTT_Connect(&mqtt) != RIL_MQTT_ERR_OK)
  {
    RIL_MQTT_Close(&mqtt);
    return false;
  }

  RIL_MQTT_Subscribe(&mqtt, 1, "devices/node1/cmd", QOS_1);
  return (RIL_MQTT_Publish(&mqtt, 2, "devices/node1/telemetry",
                           (const uint8_t *)payload, (uint32_t)strlen(payload),
                           QOS_1, false) == RIL_MQTT_ERR_OK);
}
```

<details>
<summary><b>More snippets: Send Text SMS & TCP Client Socket</b></summary>

**Text SMS ([`Example/RIL_SMS`](Example/RIL_SMS/)):**
```c
#include "ril_sms.h"

bool sms_send_example(void)
{
  uint32_t msgRef = 0;
  char number[] = "+15551234567";
  uint8_t text[] = "Hello from STM32 + RIL";

  if (RIL_SMS_SetStorage(RIL_SMS_STORAGE_TYPE_SM, NULL, NULL) != RIL_AT_SUCCESS)
    return false;

  return (RIL_SMS_SendSMS_Text(number, (uint8_t)strlen(number),
                               LIB_SMS_CHARSET_GSM, text,
                               sizeof(text) - 1u, &msgRef) == RIL_AT_SUCCESS);
}
```

**TCP Client Socket ([`Example/RIL_Socket`](Example/RIL_Socket/)):**
```c
#include "ril_socket.h"

void tcp_echo_example(void)
{
  uint8_t sockId = 0;
  const uint8_t tx[] = "PING\r\n";
  uint8_t rx[128];
  uint32_t rxLen = 0;

  if (RIL_SOC_Open(1, RIL_SOC_TYPE_TCP, "tcpbin.com", 4242, 0,
                   RIL_SOC_ACCESS_BUFFER, &sockId) == RIL_SOC_SUCCESS)
  {
    if (RIL_SOC_Send(sockId, tx, sizeof(tx) - 1u, NULL, 0) == RIL_SOC_SUCCESS)
    {
      RIL_SOC_Recv(sockId, rx, sizeof(rx), &rxLen);
    }
    RIL_SOC_Close(sockId);
  }
}
```

</details>

---

## Configuration (`ril_config.h`)

[`SourceCode/inc/ril_config_defaults.h`](SourceCode/inc/ril_config_defaults.h) resolves settings in this precedence order:
1. Compiler `-D` preprocessor defines
2. User `ril_config.h` on the include path (auto-detected via `__has_include("ril_config.h")`, or forced with `-DRIL_USE_CONFIG_HEADER=1`)
3. Built-in `#ifndef` defaults

| Macro | Default | Description |
|---|---|---|
| `RIL_USE_OS` | `0` | `1` = CMSIS-RTOS v2 mutex + `osDelay`/`osKernelGetTickCount`; `0` = bare-metal `HAL_Delay`/`HAL_GetTick` |
| `RIL_LOG_ENABLE` | `0` | `1` = enable RIL logs; `0` = compile out logs as `((void)0)` |
| `RIL_TRANSPORT_UARTSTREAM` | `1` | `1` = compile STM32 `UARTStream` backend; `0` = custom transport only |
| `RIL_RX_STREAM_SIZE` | `512` | UART RX ring buffer size (bytes) |
| `RIL_TX_STREAM_SIZE` | `512` | UART TX ring buffer size (bytes) |
| `RIL_LINE_LEN` | `512` | Max single AT/URC line buffer (bytes) |
| `RIL_URC_RING_SIZE` | `1024u` | Circular byte-ring size (bytes) for URCs arriving during active AT commands |
| `RIL_URC_QUEUE_SIZE` | `8u` | Deprecated compatibility macro (superseded by `RIL_URC_RING_SIZE`) |
| `RIL_INIT_RETRY` | `10` | `AT` sync retries inside `RIL_deInitialize()` |
| `RIL_POWER_RESTART_DELAY_MS` | `1000u` | Settling delay (ms) after `RIL_POWER_COMMAND_RESTART` (ignored when `powerCommandCb == NULL`; examples use `13000u`) |
| `RIL_INIT_ENABLE_CTZU` | `0` | `1` = send `AT+CTZU=1` during `RIL_deInitialize()` |
| `RIL_URC_QIND_CSQ_DEFAULT` | `0` | Default enable flag for `URC_QIND_CSQ` in [`ril_urc.h`](SourceCode/inc/ril_urc.h) |

<details>
<summary>Sample <code>Core/Inc/ril_config.h</code> with custom logger</summary>

When `RIL_LOG_ENABLE == 1`, RIL includes `"log.h"` by default. To map logs to another logger (`printf`, RTT, etc.) without `log.h`, define all five `RIL_LOG_*` macros in `ril_config.h`:

```c
#ifndef _RIL_CONFIG_H_
#define _RIL_CONFIG_H_

#include "my_platform_log.h"

#define RIL_USE_OS                 1
#define RIL_LOG_ENABLE             1
#define RIL_URC_RING_SIZE          1024u
#define RIL_POWER_RESTART_DELAY_MS 13000u
#define RIL_INIT_ENABLE_CTZU       1

#define RIL_LOG_TRACE(fmt, ...)    MY_LOG_TRACE(fmt, ##__VA_ARGS__)
#define RIL_LOG_DEBUG(fmt, ...)    MY_LOG_DEBUG(fmt, ##__VA_ARGS__)
#define RIL_LOG_INFO(fmt, ...)     MY_LOG_INFO(fmt, ##__VA_ARGS__)
#define RIL_LOG_WARN(fmt, ...)     MY_LOG_WARN(fmt, ##__VA_ARGS__)
#define RIL_LOG_ERROR(fmt, ...)    MY_LOG_ERROR(fmt, ##__VA_ARGS__)

#endif /* _RIL_CONFIG_H_ */
```

</details>

---

## API Overview

| Module | Header | Main Functions |
|---|---|---|
| **Core & Transport** | [`ril.h`](SourceCode/inc/ril.h), [`ril_transport.h`](SourceCode/inc/ril_transport.h) | `RIL_initialize`, `RIL_initializeWithTransport`, `RIL_deInitialize`, `RIL_ServiceRoutine`, `RIL_SendATCmd`, `RIL_SendBinaryData`, `RIL_AT_GetErrCode` |
| **System** | [`ril_system.h`](SourceCode/inc/ril_system.h) | `RIL_SYS_GetIMEI`, `RIL_SYS_GetFirmwareVersion`, `RIL_SYS_GetModel`, `RIL_SYS_GetSerialNumber`, `RIL_SYS_GetPowerSupply`, `RIL_SYS_GetFullSystemReport`, `RIL_SYS_PowerOff` |
| **SIM** | [`ril_sim.h`](SourceCode/inc/ril_sim.h) | `RIL_SIM_GetSimState`, `RIL_SIM_GetIMSI`, `RIL_SIM_GetCCID` |
| **Network** | [`ril_network.h`](SourceCode/inc/ril_network.h) | `RIL_NW_GetGSMState`, `RIL_NW_GetGPRSState`, `RIL_NW_SetAPNEx`, `RIL_NW_OpenPDPContext`, `RIL_NW_GetIP`, `RIL_NW_SetDNS`, `RIL_NW_GetSignalQuality`, `RIL_NW_GetExtendedSignalQuality`, `RIL_NW_SetNTP` |
| **SMS** | [`ril_sms.h`](SourceCode/inc/ril_sms.h), [`lib_ril_sms.h`](SourceCode/inc/lib_ril_sms.h) | `RIL_SMS_SetStorage`, `RIL_SMS_GetStorage`, `RIL_SMS_SendSMS_Text`, `RIL_SMS_SendSMS_PDU`, `RIL_SMS_ReadSMS_Text`, `RIL_SMS_ReadSMS_PDU`, `RIL_SMS_DeleteSMS` |
| **HTTP / HTTPS** | [`ril_http.h`](SourceCode/inc/ril_http.h) | `RIL_HTTP_Init`, `RIL_HTTP_CfgContextId`, `RIL_HTTP_CfgSSL`, `RIL_HTTP_SetURL`, `RIL_HTTP_Get`, `RIL_HTTP_Post`, `RIL_HTTP_Put`, `RIL_HTTP_ReadToBuf`, `RIL_HTTP_ReadLineStream`, `RIL_HTTP_Stop` |
| **MQTT** | [`ril_mqtt_client.h`](SourceCode/inc/ril_mqtt_client.h) | `RIL_MQTT_InitClient`, `RIL_MQTT_ConfigSSL`, `RIL_MQTT_ConfigWill`, `RIL_MQTT_Open`, `RIL_MQTT_Connect`, `RIL_MQTT_Subscribe`, `RIL_MQTT_Publish`, `RIL_MQTT_ReadMessage`, `RIL_MQTT_Close` |
| **File / UFS** | [`ril_file.h`](SourceCode/inc/ril_file.h) | `RIL_FILE_GetSpace`, `RIL_FILE_List`, `RIL_FILE_Upload`, `RIL_FILE_Download`, `RIL_FILE_Open`, `RIL_FILE_Read`, `RIL_FILE_Write`, `RIL_FILE_Seek`, `RIL_FILE_Close`, `RIL_FILE_Delete` |
| **Socket** | [`ril_socket.h`](SourceCode/inc/ril_socket.h) | `RIL_SOC_Open`, `RIL_SOC_Send`, `RIL_SOC_Recv`, `RIL_SOC_GetStates`, `RIL_SOC_Close` |
| **Telephony** | [`ril_telephony.h`](SourceCode/inc/ril_telephony.h) | `RIL_Telephony_Dial`, `RIL_Telephony_Answer`, `RIL_Telephony_Hangup` |
| **Date / Time** | [`ril_dateTime.h`](SourceCode/inc/ril_dateTime.h) | `RIL_DateTime_Get`, `RIL_DateTime_Set`, `RIL_TimeZoneUpdate_Set`, `RIL_TimeZone_Get` |

### Error Handling

Core functions return [`RIL_ATSndError`](SourceCode/inc/ril_error.h) (`RIL_AT_SUCCESS = 0`, `RIL_AT_FAILED = -1`, `RIL_AT_TIMEOUT = -2`, `RIL_AT_BUSY = -3`, `RIL_AT_INVALID_PARAM = -4`, `RIL_AT_UNINITIALIZED = -5`). Protocol headers (`ril_http.h`, `ril_mqtt_client.h`, `ril_file.h`, `ril_socket.h`) define typed error enums. When an AT command fails with `+CME ERROR: <code>` or `+CMS ERROR: <code>`, retrieve the code via `RIL_AT_GetErrCode()`:

```c
RIL_ATSndError err = RIL_SMS_SendSMS_Text(number, len, LIB_SMS_CHARSET_GSM, msg, msgLen, &ref);
switch (err)
{
case RIL_AT_SUCCESS:
  break;
case RIL_AT_TIMEOUT:
  /* Modem did not respond within timeout */
  break;
case RIL_AT_FAILED:
  /* Inspect RIL_AT_GetErrCode() for +CME/+CMS error code */
  break;
default:
  break;
}
```

---

## Architecture & Porting (`RIL_Transport`)

All core AT framing and protocol modules talk to I/O and time exclusively through [`RIL_Transport`](SourceCode/inc/ril_transport.h):

```text
Application
  └── Protocol Modules (HTTP, MQTT, SMS, Socket, File, Network, ...)
        └── RIL Core (AT Engine, Binary Framing, URC Parser & Ring Buffer)
              └── RIL_Transport
                    ├── STM32 UARTStream (DMA / IT)   [RIL_TRANSPORT_UARTSTREAM=1]
                    └── Custom MCU / POSIX / PC Mock  [RIL_TRANSPORT_UARTSTREAM=0]
```

To run RIL on another MCU (ESP32, nRF, STM32 LL), POSIX UART, or a custom driver, set `RIL_TRANSPORT_UARTSTREAM=0` and pass a [`RIL_Transport`](SourceCode/inc/ril_transport.h) table:

```c
static const RIL_Transport myTransport = {
    .write            = my_uart_write,
    .flush            = my_uart_flush,
    .available        = my_uart_available,
    .readBytes        = my_uart_read_bytes,
    .readUntilChar    = my_uart_read_until_char,
    .readUntilPattern = my_uart_read_until_pattern,
    .txSpace          = my_uart_tx_space,
    .txPending        = my_uart_tx_pending,
    .getTickMs        = my_get_tick_ms,
    .delayMs          = my_delay_ms,
    .ctx              = &myUartCtx
};

RIL_initializeWithTransport(&myTransport, on_urc, NULL, NULL);
```

See [`ril_transport_uartstream.c`](SourceCode/src/ril_transport_uartstream.c) and [`ril_transport_mock.c`](Tests/mock/ril_transport_mock.c) for reference implementations.

---

## Examples

Nine **STM32F407 + Quectel EC200U** examples live under [`Example/`](Example/). Each includes a CubeMX `.ioc`, Keil MDK-ARM `.uvprojx`, `Core/Inc/ril_config.h`, `SerialLog` on `UART5`, and a `CMakeLists.txt`:

| Example | Modules | Description |
|---|---|---|
| [`Example/RIL_Basic`](Example/RIL_Basic/) | `ril`, `ril_system` | Init/power callbacks, URC dispatch, system report, battery, alive check |
| [`Example/RIL_Network_SIM`](Example/RIL_Network_SIM/) | `ril_sim`, `ril_network` | SIM state, IMSI/CCID, GSM/GPRS registration, CSQ + LTE signal info, APN/DNS/PDP IP |
| [`Example/RIL_SMS`](Example/RIL_SMS/) | `ril_sms`, `lib_ril_sms` | Storage query/select, text SMS send, `+CMTI` receive, read and delete |
| [`Example/RIL_HTTP`](Example/RIL_HTTP/) | `ril_http`, `ril_network` | PDP activation, HTTP GET (`ReadToBuf`), HTTP POST (`ReadLineStream`), HTTPS SSL config |
| [`Example/RIL_MQTT`](Example/RIL_MQTT/) | `ril_mqtt_client`, `ril_network` | Client init, LWT, broker open/connect, subscribe, publish, `+QMTRECV`/`+QMTSTAT` reconnect |
| [`Example/RIL_File`](Example/RIL_File/) | `ril_file` | UFS space/free, `Mkdir`/`Upload`/`List`/`Download`, binary Open/Write/Seek/Read/Close |
| [`Example/RIL_Socket`](Example/RIL_Socket/) | `ril_socket`, `ril_network` | TCP client `RIL_SOC_Open`, `RIL_SOC_GetStates`, `RIL_SOC_Send`, `RIL_SOC_Recv`, `RIL_SOC_Close` |
| [`Example/RIL_Telephony`](Example/RIL_Telephony/) | `ril_telephony` | Incoming `+CLIP`/`+CRING` auto-answer and hangup, optional `RIL_Telephony_Dial` |
| [`Example/RIL_DateTime`](Example/RIL_DateTime/) | `ril_dateTime`, `ril_network` | RTC `Get`/`Set`, NITZ (`CTZU`/`CTZR` and `+CTZV`/`+CTZE` URCs), NTP sync |

<details>
<summary>Building an example (Keil MDK-ARM or CMake)</summary>

- **Keil MDK-ARM:** Open `Example/<Name>/MDK-ARM/<Name>.uvprojx` and build (`F7`).
- **CMake (`arm-none-eabi-gcc`):**
  ```bash
  cmake -S Example/RIL_Basic -B build/ex_basic -G Ninja \
        -DCMAKE_SYSTEM_NAME=Generic \
        -DCMAKE_C_COMPILER=arm-none-eabi-gcc \
        -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY
  cmake --build build/ex_basic
  ```

</details>

---

## Running Tests

A Unity/CTest suite using a mock UART transport lives under [`Tests/`](Tests/) and compiles natively on PC without STM32 hardware:

```bash
cmake -B build -G Ninja -DRIL_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

---

## Troubleshooting

| Symptom | Likely Cause | Fix |
|---|---|---|
| `RIL_initialize()` returns `RIL_AT_TIMEOUT` | UART callbacks missing, wrong baud rate, or insufficient boot wait | Verify `115200 8N1` and RX/TX DMA or IT callbacks (`RIL_rxCpltHandle`, `RIL_txCpltHandle`, `RIL_errorHandle`). If using a power callback, check `PWRKEY`/`RESET` polarity and `RIL_POWER_RESTART_DELAY_MS`; if modem is always on, pass `NULL` |
| Modem resets during boot or attach | Supply brownout on RF burst | Ensure the rail supports > 2 A peaks with bulk capacitance close to the module |
| URCs dropped or delayed | `RIL_ServiceRoutine()` called too rarely or ring full | Call `RIL_ServiceRoutine()` every 20 to 50 ms and increase `RIL_URC_RING_SIZE` in `ril_config.h` |
| HTTP / MQTT / Socket connection fails | PDP context inactive or network not registered | Verify `SIM_STAT_READY`, GSM/GPRS registration, `RIL_NW_SetAPNEx()`, and `RIL_NW_OpenPDPContext()` succeed first |

---

## Contributing

1. Fork the repository and create a feature branch.
2. Run the PC test suite (`ctest --test-dir build --output-on-failure`) and verify ARM compilation.
3. Open a pull request.

## License

Licensed under the [MIT License](LICENSE).
