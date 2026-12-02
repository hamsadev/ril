/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : RIL Basic & URC Example (STM32F407ZGTx + Quectel EC200U)
 ******************************************************************************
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
#include "ril_system.h"
#include <string.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define HEARTBEAT_INTERVAL_MS 10000u
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void _RIL_PowerCommandCallback(RIL_PowerCommand powerCmd);
static void _RIL_UrcCallback(RIL_URCInfo *info);
static void _RIL_InitResultCallback(RIL_ATSndError result);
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
  case URC_RDY:
    logInfo("URC: Modem ready");
    break;
  case URC_CPIN:
    logInfo("URC: SIM status -> %s", info->paramCount > 0 ? info->params[0].str : "?");
    break;
  case URC_CREG:
  case URC_CEREG:
    logInfo("URC: Network registration -> %s", info->paramCount > 0 ? info->params[0].str : "?");
    break;
  case URC_QIND_CSQ:
    logInfo("URC: Signal quality -> rssi=%s ber=%s",
            info->paramCount > 1 ? info->params[1].str : "?",
            info->paramCount > 2 ? info->params[2].str : "?");
    break;
  default:
    logDebug("URC: type=%d params=%u", (int)info->urcType, info->paramCount);
    break;
  }
}

static void _RIL_InitResultCallback(RIL_ATSndError result)
{
  if (result == RIL_AT_SUCCESS)
  {
    logInfo("RIL async init callback: SUCCESS");
  }
  else
  {
    logError("RIL async init callback: FAILED (%d)", (int)result);
  }
}
/* USER CODE END 0 */

/**
 * @brief  The application entry point.
 * @retval int
 */
int main(void)
{
  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/
  HAL_Init();
  SystemClock_Config();

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_DMA_Init();
  MX_USART1_UART_Init();
  MX_UART5_Init();
  MX_TIM6_Init();

  /* USER CODE BEGIN 2 */
  SerialLog_Init(&huart5);
  HAL_TIM_Base_Start_IT(&htim6);

  logInfo("=== RIL_Basic Example Starting ===");

  if (RIL_initialize(&huart1, _RIL_UrcCallback, _RIL_PowerCommandCallback,
                     _RIL_InitResultCallback) != RIL_AT_SUCCESS)
  {
    logError("RIL initialization failed");
    while (1)
    {
      HAL_Delay(1000);
    }
  }

  logInfo("RIL initialization success");

  /* Query complete modem system report (IMEI, firmware, model, CCID, etc.) */
  static char sysReport[512];
  memset(sysReport, 0, sizeof(sysReport));
  if (RIL_SYS_GetFullSystemReport(sysReport, sizeof(sysReport)) == RIL_AT_SUCCESS)
  {
    logInfo("%s", sysReport);
  }
  else
  {
    logWarn("Failed to read system report (err=%u)", RIL_AT_GetErrCode());
  }

  uint32_t battCap = 0;
  uint32_t battMv = 0;
  if (RIL_SYS_GetPowerSupply(&battCap, &battMv) == RIL_AT_SUCCESS)
  {
    logInfo("Power supply: %lu%%, %lu mV", (unsigned long)battCap, (unsigned long)battMv);
  }

  uint32_t lastHeartbeat = HAL_GetTick();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* Process queued & incoming URCs */
    RIL_ServiceRoutine();

    if ((HAL_GetTick() - lastHeartbeat) >= HEARTBEAT_INTERVAL_MS)
    {
      lastHeartbeat = HAL_GetTick();
      logInfo("Modem alive: %s", RIL_IsModulePowered() ? "YES" : "NO");
    }

    HAL_Delay(20);
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
 * @brief System Clock Configuration
 * @retval None
 */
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
  /* USER CODE BEGIN Error_Handler_Debug */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  (void)file;
  (void)line;
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
