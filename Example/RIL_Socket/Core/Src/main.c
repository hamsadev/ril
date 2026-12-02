/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : RIL Socket Example (STM32F407ZGTx + Quectel EC200U)
 ******************************************************************************
 * Demonstrates:
 *   - Activating PDP context (ril_network.h)
 *   - Opening a TCP client socket in buffer mode (RIL_SOC_Open)
 *   - Querying active socket states (RIL_SOC_GetStates)
 *   - Sending & receiving TCP data (RIL_SOC_Send, RIL_SOC_Recv)
 *   - Closing the socket cleanly (RIL_SOC_Close)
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
#include "ril_network.h"
#include "ril_sim.h"
#include "ril_socket.h"
#include <stdbool.h>
#include <string.h>
/* USER CODE END Includes */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define DEMO_PDP_CID         1u
#define DEMO_APN             "internet"
#define DEMO_TCP_HOST        "tcpbin.com"
#define DEMO_TCP_PORT        4242u
/* USER CODE END PD */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
static uint8_t g_sockRxBuf[256];
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void _RIL_PowerCommandCallback(RIL_PowerCommand powerCmd);
static bool _bringUpPdpContext(void);
static void _runSocketDemo(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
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

static void _runSocketDemo(void)
{
  if (!_bringUpPdpContext())
  {
    logError("Failed to bring up PDP context");
    return;
  }

  uint8_t connectId = 0;
  logInfo("Opening TCP socket to %s:%u...", DEMO_TCP_HOST, DEMO_TCP_PORT);

  if (RIL_SOC_Open(DEMO_PDP_CID, RIL_SOC_TYPE_TCP, DEMO_TCP_HOST,
                   DEMO_TCP_PORT, 0, RIL_SOC_ACCESS_BUFFER, &connectId) != RIL_SOC_SUCCESS)
  {
    logError("RIL_SOC_Open failed");
    return;
  }

  logInfo("TCP socket opened, connectId=%u", connectId);
  RIL_SOC_GetStates();

  const char *msg = "Hello from STM32F407 RIL Socket!\n";
  if (RIL_SOC_Send(connectId, (const uint8_t *)msg, (uint32_t)strlen(msg), NULL, 0) == RIL_SOC_SUCCESS)
  {
    logInfo("Sent TCP payload (%u B)", (unsigned)strlen(msg));
  }
  else
  {
    logError("RIL_SOC_Send failed");
  }

  /* Allow echo server time to reply while servicing URCs */
  for (uint32_t i = 0; i < 40; i++)
  {
    RIL_ServiceRoutine();
    HAL_Delay(50);
  }

  uint32_t rxLen = 0;
  for (uint32_t attempt = 0; attempt < 5u && rxLen == 0u; attempt++)
  {
    if (RIL_SOC_Recv(connectId, g_sockRxBuf, sizeof(g_sockRxBuf) - 1u, &rxLen) == RIL_SOC_SUCCESS && rxLen > 0u)
    {
      break;
    }
    RIL_ServiceRoutine();
    HAL_Delay(1000);
  }
  logInfo("RIL_SOC_Recv reported %lu bytes", (unsigned long)rxLen);
  if (rxLen > 0u)
  {
    g_sockRxBuf[rxLen] = '\0';
    logInfo("TCP Echo RX: %s", (const char *)g_sockRxBuf);
  }

  if (RIL_SOC_Close(connectId) == RIL_SOC_SUCCESS)
  {
    logInfo("TCP socket %u closed", connectId);
  }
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

  logInfo("=== RIL_Socket Example Starting ===");

  if (RIL_initialize(&huart1, NULL, _RIL_PowerCommandCallback, NULL) != RIL_AT_SUCCESS)
  {
    logError("RIL initialization failed");
    while (1)
    {
      HAL_Delay(1000);
    }
  }

  _runSocketDemo();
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
