/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : RIL MQTT Example (STM32F407ZGTx + Quectel EC200U)
 ******************************************************************************
 * Demonstrates:
 *   - Bringing up GPRS/LTE PDP context (ril_network.h)
 *   - Initializing & configuring MQTT client (version, LWT, receive mode)
 *   - Opening TCP/MQTT session, connecting, subscribing & publishing telemetry
 *   - Handling incoming +QMTRECV and link-state +QMTSTAT URCs
 *
 * Hardware Connections:
 *   - USART1 (PA9 TX / PA10 RX, DMA): Quectel EC200U AT interface (115200 8N1)
 *   - UART5  (PC12 TX / PD2 RX, DMA): SerialLog debug output (115200 8N1)
 *   - PE6 (EC_PWR_KEY), PA8 (EC_RST): Modem power & reset control
 ******************************************************************************
 */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "dma.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "log.h"
#include "ril.h"
#include "ril_mqtt_client.h"
#include "ril_network.h"
#include "ril_sim.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
/* USER CODE END Includes */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define DEMO_PDP_CID         1u
#define DEMO_APN             "internet"
#define DEMO_MQTT_BROKER     "broker.hivemq.com"
#define DEMO_MQTT_PORT       1883u
#define DEMO_MQTT_CLIENT_ID  "stm32_ril_ec200u_demo"
#define DEMO_MQTT_PUB_TOPIC  "stm32/ril/telemetry"
#define DEMO_MQTT_SUB_TOPIC  "stm32/ril/command"
#define DEMO_PUB_INTERVAL_MS 10000u
/* USER CODE END PD */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
static RIL_MQTTClient g_mqttClient;
static volatile bool g_mqttDisconnected = false;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void _RIL_PowerCommandCallback(RIL_PowerCommand powerCmd);
static void _RIL_UrcCallback(RIL_URCInfo *info);
static bool _bringUpPdpContext(void);
static bool _connectAndSubscribeMqtt(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static void _RIL_UrcCallback(RIL_URCInfo *info)
{
  if (info == NULL)
  {
    return;
  }

  switch (info->urcType)
  {
  case URC_QMTRECV:
    /* +QMTRECV: <client_idx>,<msgid>,<topic>[,<payload_len>],<payload> */
    logInfo("MQTT RX topic=%s payload=%s",
            info->paramCount > 2 ? info->params[2].str : "?",
            info->paramCount > 4 ? info->params[4].str :
            (info->paramCount > 3 ? info->params[3].str : ""));
    break;
  case URC_QMTSTAT:
    logWarn("URC +QMTSTAT: client=%s err=%s",
            info->paramCount > 0 ? info->params[0].str : "?",
            info->paramCount > 1 ? info->params[1].str : "?");
    g_mqttDisconnected = true;
    break;
  case URC_QMTPING:
    logWarn("URC +QMTPING timeout");
    g_mqttDisconnected = true;
    break;
  default:
    break;
  }
}

static bool _bringUpPdpContext(void)
{
  uint32_t start = HAL_GetTick();
  while ((HAL_GetTick() - start) < 60000u)
  {
    Enum_SIMState sim = SIM_STAT_UNSPECIFIED;
    RIL_NW_State gprs = RIL_NW_State_Unknown;
    if (RIL_SIM_GetSimState(&sim) == RIL_AT_SUCCESS && sim == SIM_STAT_READY &&
        RIL_NW_GetGPRSState(&gprs) == RIL_AT_SUCCESS &&
        (gprs == RIL_NW_State_Registered || gprs == RIL_NW_State_RegisteredRoaming))
    {
      if (RIL_NW_SetAPNEx(DEMO_PDP_CID, RIL_NW_AAuthType_None,
                          RIL_NW_ContextType_IPV4, DEMO_APN, NULL, NULL) == RIL_AT_SUCCESS &&
          RIL_NW_OpenPDPContext(DEMO_PDP_CID) == RIL_AT_SUCCESS)
      {
        return true;
      }
    }
    RIL_ServiceRoutine();
    HAL_Delay(2000);
  }
  return false;
}

static bool _connectAndSubscribeMqtt(void)
{
  RIL_MQTT_InitClient(&g_mqttClient, DEMO_MQTT_CLIENT_ID, NULL, NULL, 60, true);
  RIL_MQTT_ConfigVersion(&g_mqttClient, MQTT_VERSION_3_1_1);
  RIL_MQTT_ConfigReceiveMode(&g_mqttClient, MQTT_RECV_MODE_URC, 1);

  MQTT_WillConfig willCfg = {
      .willEnable = true,
      .willQos = QOS_1,
      .willRetain = true,
      .willTopic = "stm32/ril/status",
      .willMessage = "offline",
  };
  RIL_MQTT_ConfigWill(&g_mqttClient, &willCfg);

  if (RIL_MQTT_Open(&g_mqttClient, DEMO_MQTT_BROKER, DEMO_MQTT_PORT) != RIL_MQTT_ERR_OK)
  {
    logError("MQTT open failed (%s:%u)", DEMO_MQTT_BROKER, DEMO_MQTT_PORT);
    return false;
  }

  if (RIL_MQTT_Connect(&g_mqttClient) != RIL_MQTT_ERR_OK)
  {
    logError("MQTT connect failed");
    RIL_MQTT_Close(&g_mqttClient);
    return false;
  }

  if (RIL_MQTT_Subscribe(&g_mqttClient, 1, DEMO_MQTT_SUB_TOPIC, QOS_1) != RIL_MQTT_ERR_OK)
  {
    logWarn("MQTT subscribe failed");
  }
  else
  {
    logInfo("Subscribed to %s", DEMO_MQTT_SUB_TOPIC);
  }

  g_mqttDisconnected = false;
  return true;
}
/* USER CODE END 0 */

int main(void)
{
  HAL_Init();
  SystemClock_Config();

  MX_GPIO_Init();
  MX_DMA_Init();
  MX_USART1_UART_Init();
  MX_UART5_Init();
  MX_TIM6_Init();

  /* USER CODE BEGIN 2 */
  SerialLog_Init(&huart5);
  HAL_TIM_Base_Start_IT(&htim6);

  logInfo("=== RIL_MQTT Example Starting ===");

  if (RIL_initialize(&huart1, _RIL_UrcCallback, _RIL_PowerCommandCallback, NULL) != RIL_AT_SUCCESS)
  {
    logError("RIL initialization failed");
    while (1)
    {
      HAL_Delay(1000);
    }
  }

  if (_bringUpPdpContext())
  {
    _connectAndSubscribeMqtt();
  }

  uint32_t lastPub = HAL_GetTick();
  uint32_t seq = 0;
  /* USER CODE END 2 */

  while (1)
  {
    RIL_ServiceRoutine();

    if (g_mqttDisconnected)
    {
      logWarn("Reconnecting MQTT...");
      RIL_MQTT_Close(&g_mqttClient);
      HAL_Delay(2000);
      _connectAndSubscribeMqtt();
    }

    if (g_mqttClient.isConnected && (HAL_GetTick() - lastPub) >= DEMO_PUB_INTERVAL_MS)
    {
      lastPub = HAL_GetTick();
      char payload[96];
      int n = snprintf(payload, sizeof(payload),
                       "{\"seq\":%lu,\"uptime_ms\":%lu}",
                       (unsigned long)seq++, (unsigned long)HAL_GetTick());
      if (n > 0)
      {
        RIL_MQTT_Err err = RIL_MQTT_Publish(&g_mqttClient, (uint16_t)(seq & 0xFFFFu),
                                            DEMO_MQTT_PUB_TOPIC,
                                            (const uint8_t *)payload, (uint32_t)n,
                                            QOS_1, false);
        logInfo("MQTT Publish #%lu -> %s (err=%d)",
                (unsigned long)seq, payload, (int)err);
      }
    }

    HAL_Delay(20);
  }
}

void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 168;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM6)
  {
    SerialLog_Routine();
  }
}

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
    break;
  case RIL_POWER_COMMAND_RESTART:
    HAL_GPIO_WritePin(EC_RST_GPIO_Port, EC_RST_Pin, GPIO_PIN_RESET);
    HAL_Delay(150);
    HAL_GPIO_WritePin(EC_RST_GPIO_Port, EC_RST_Pin, GPIO_PIN_SET);
    break;
  }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  switch ((uint32_t)huart->Instance)
  {
  case USART1_BASE:
    RIL_rxCpltHandle();
    break;
  case UART5_BASE:
    SerialLog_RxCpltCallback();
    break;
  default:
    break;
  }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
  switch ((uint32_t)huart->Instance)
  {
  case USART1_BASE:
    RIL_txCpltHandle();
    break;
  case UART5_BASE:
    SerialLog_TxCpltCallback();
    break;
  default:
    break;
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  switch ((uint32_t)huart->Instance)
  {
  case USART1_BASE:
    RIL_errorHandle();
    break;
  case UART5_BASE:
    SerialLog_ErrorCallback();
    break;
  default:
    break;
  }
}
/* USER CODE END 4 */

void Error_Handler(void)
{
  __disable_irq();
  while (1)
  {
  }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
  (void)file;
  (void)line;
}
#endif
