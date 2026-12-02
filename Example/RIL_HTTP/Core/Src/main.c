/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : RIL HTTP/HTTPS Example (STM32F407ZGTx + Quectel EC200U)
 ******************************************************************************
 * Demonstrates:
 *   - Activating PDP context (ril_network.h)
 *   - HTTP GET request & buffer read (RIL_HTTP_Get + RIL_HTTP_ReadToBuf)
 *   - HTTP POST request & line streaming (RIL_HTTP_Post + RIL_HTTP_ReadLineStream)
 *   - Optional HTTPS SSL context configuration (RIL_HTTP_CfgSSL)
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
#include "ril_http.h"
#include "ril_network.h"
#include "ril_sim.h"
#include <stdbool.h>
#include <string.h>
/* USER CODE END Includes */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define DEMO_PDP_CID         1u
#define DEMO_APN             "internet"
#define DEMO_HTTP_GET_URL    "http://httpbin.org/get"
#define DEMO_HTTP_POST_URL   "http://httpbin.org/post"
#define DEMO_HTTPS_GET_URL   "https://httpbin.org/get"
#define DEMO_HTTPS_ENABLE    0  /* Set to 1 after provisioning SSL certs on sslctx=1 */
/* USER CODE END PD */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
static uint8_t g_httpRxBuf[1024];
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void _RIL_PowerCommandCallback(RIL_PowerCommand powerCmd);
static bool _httpLineCallback(const uint8_t *chunk, uint32_t len, void *ctx);
static bool _bringUpPdpContext(void);
static void _runHttpDemo(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static bool _httpLineCallback(const uint8_t *chunk, uint32_t len, void *ctx)
{
  (void)ctx;
  logInfo("[HTTP Stream] %.*s", (int)len, (const char *)chunk);
  return true;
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

static void _runHttpDemo(void)
{
  if (!_bringUpPdpContext())
  {
    logError("Failed to bring up PDP context");
    return;
  }

  RIL_HTTPClient client;
  RIL_HTTP_Init(&client, DEMO_PDP_CID, 0);
  RIL_HTTP_CfgContextId(&client, DEMO_PDP_CID);
  RIL_HTTP_CfgSSL(&client, 0);
  RIL_HTTP_CfgRspHeader(&client, false);
  RIL_NW_SetDNS(DEMO_PDP_CID, "8.8.8.8", "1.1.1.1");
  RIL_HTTP_CfgUserAgent(&client, "STM32-RIL/1.0");

  /* 1. HTTP GET -> ReadToBuf */
  logInfo("--- HTTP GET %s ---", DEMO_HTTP_GET_URL);
  if (RIL_HTTP_SetURL(&client, DEMO_HTTP_GET_URL, 30) == RIL_HTTP_OK &&
      RIL_HTTP_Get(&client, 30) == RIL_HTTP_OK)
  {
    logInfo("HTTP Status=%lu, Content-Length=%lu",
            (unsigned long)client.lastStatus, (unsigned long)client.lastLength);

    uint32_t actualLen = 0;
    if (RIL_HTTP_ReadToBuf(&client, g_httpRxBuf, sizeof(g_httpRxBuf) - 1u, &actualLen, 30) == RIL_HTTP_OK)
    {
      g_httpRxBuf[actualLen] = '\0';
      logInfo("HTTP GET Body (%lu B):\r\n%s", (unsigned long)actualLen, (const char *)g_httpRxBuf);
    }
  }
  else
  {
    logError("HTTP GET failed (err=%d)", (int)client.lastErr);
  }

  /* 2. HTTP POST -> ReadLineStream */
  logInfo("--- HTTP POST %s ---", DEMO_HTTP_POST_URL);
  const char *postBody = "device=stm32f407&modem=ec200u&status=ok";
  RIL_HTTP_CfgContentType(&client, RIL_HTTP_CONTENT_TYPE_APPLICATION_X_WWW_FORM_URL_ENCODED);

  if (RIL_HTTP_SetURL(&client, DEMO_HTTP_POST_URL, 30) == RIL_HTTP_OK &&
      RIL_HTTP_Post(&client, postBody, (uint32_t)strlen(postBody), 15, 30) == RIL_HTTP_OK)
  {
    logInfo("POST Status=%lu, streaming response...", (unsigned long)client.lastStatus);
    if (RIL_HTTP_ReadLineStream(&client, _httpLineCallback, NULL, 30) != RIL_HTTP_OK)
    {
      logWarn("HTTP ReadLineStream error=%d", (int)client.lastErr);
    }
  }
  else
  {
    logError("HTTP POST failed (err=%d)", (int)client.lastErr);
  }

#if DEMO_HTTPS_ENABLE
  logInfo("--- HTTPS GET %s ---", DEMO_HTTPS_GET_URL);
  const char *sslSec = "AT+QSSLCFG=\"seclevel\",1,0";
  const char *sslVer = "AT+QSSLCFG=\"sslversion\",1,4";
  const char *sslSni = "AT+QSSLCFG=\"sni\",1,1";
  RIL_SendATCmd(sslSec, (uint32_t)strlen(sslSec), NULL, NULL, 5000);
  RIL_SendATCmd(sslVer, (uint32_t)strlen(sslVer), NULL, NULL, 5000);
  RIL_SendATCmd(sslSni, (uint32_t)strlen(sslSni), NULL, NULL, 5000);
  RIL_HTTP_CfgSSL(&client, 1);
  if (RIL_HTTP_SetURL(&client, DEMO_HTTPS_GET_URL, 30) == RIL_HTTP_OK &&
      RIL_HTTP_Get(&client, 30) == RIL_HTTP_OK)
  {
    uint32_t actualLen = 0;
    if (RIL_HTTP_ReadToBuf(&client, g_httpRxBuf, sizeof(g_httpRxBuf) - 1u, &actualLen, 30) == RIL_HTTP_OK)
    {
      g_httpRxBuf[actualLen] = '\0';
      logInfo("HTTPS GET Body (%lu B): %s", (unsigned long)actualLen, (const char *)g_httpRxBuf);
    }
  }
  else
  {
    logError("HTTPS GET failed (err=%d, status=%lu)", (int)client.lastErr, (unsigned long)client.lastStatus);
  }
#endif

  RIL_HTTP_Stop(&client);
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

  logInfo("=== RIL_HTTP Example Starting ===");

  if (RIL_initialize(&huart1, NULL, _RIL_PowerCommandCallback, NULL) != RIL_AT_SUCCESS)
  {
    logError("RIL initialization failed");
    while (1)
    {
      HAL_Delay(1000);
    }
  }

  _runHttpDemo();
  /* USER CODE END 2 */

  while (1)
  {
    RIL_ServiceRoutine();
    HAL_Delay(50);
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
