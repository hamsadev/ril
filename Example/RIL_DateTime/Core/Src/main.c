/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : RIL DateTime Example (STM32F407ZGTx + Quectel EC200U)
 ******************************************************************************
 * Demonstrates:
 *   - Reading & setting modem RTC via RIL_DateTime_Get / RIL_DateTime_Set
 *   - Enabling & querying automatic NITZ time zone update (CTZU / CTZR)
 *   - Handling +CTZV / +CTZE NITZ URC notifications
 *   - Synchronizing modem RTC via NTP (RIL_NW_SetNTP) when PDP is active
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
#include "ril_dateTime.h"
#include "ril_network.h"
#include "ril_sim.h"
#include <stdbool.h>
/* USER CODE END Includes */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define DEMO_PDP_CID         1u
#define DEMO_APN             "internet"
#define DEMO_NTP_SERVER      "pool.ntp.org"
#define DEMO_NTP_PORT        123u
#define DEMO_PRINT_PERIOD_MS 10000u
/* USER CODE END PD */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void _RIL_PowerCommandCallback(RIL_PowerCommand powerCmd);
static void _RIL_UrcCallback(RIL_URCInfo *info);
static void _logDateTime(const char *tag, const RIL_DateTime *dt);
static void _runDateTimeDemo(void);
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
  case URC_CTZV:
    logInfo("URC +CTZV (NITZ TZ): %s", info->paramCount > 0 ? info->params[0].str : "?");
    break;
  case URC_CTZE:
    logInfo("URC +CTZE (NITZ Extended): tz=%s dst=%s time=%s",
            info->paramCount > 0 ? info->params[0].str : "?",
            info->paramCount > 1 ? info->params[1].str : "?",
            info->paramCount > 2 ? info->params[2].str : "?");
    break;
  default:
    break;
  }
}

static void _logDateTime(const char *tag, const RIL_DateTime *dt)
{
  logInfo("%s: 20%02u-%02u-%02u %02u:%02u:%02u (TZ=%+d qhr)",
          tag, dt->year, dt->month, dt->day,
          dt->hour, dt->minute, dt->second, (int)dt->localTimezone);
}

static void _runDateTimeDemo(void)
{
  /* 1. Enable automatic NITZ timezone updates */
  if (RIL_TimeZoneUpdate_Set(1) == RIL_AT_SUCCESS)
  {
    uint8_t ctzuEnabled = 0;
    if (RIL_TimeZoneUpdate_Get(&ctzuEnabled) == RIL_AT_SUCCESS)
    {
      logInfo("Automatic time zone update (CTZU): %u", ctzuEnabled);
    }
  }

  RIL_TimeZone tz = {0};
  if (RIL_TimeZone_Get(&tz) == RIL_AT_SUCCESS)
  {
    logInfo("TimeZone reporting (CTZR): tz=%d, dst=%u", (int)tz.timezone, tz.dst);
  }

  /* 2. Read current RTC */
  RIL_DateTime dt = {0};
  if (RIL_DateTime_Get(&dt) == RIL_AT_SUCCESS)
  {
    _logDateTime("Initial RTC", &dt);
  }

  /* 3. Try NTP sync if SIM & GPRS network are available; otherwise test manual Set/Get */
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
      RIL_NW_Error nwErr = RIL_NW_Error_OperateSuccessfully;
      if (RIL_NW_SetNTP(DEMO_PDP_CID, DEMO_NTP_SERVER, DEMO_NTP_PORT, &nwErr) == RIL_AT_SUCCESS)
      {
        logInfo("NTP sync triggered (%s:%u, err=%d)", DEMO_NTP_SERVER, DEMO_NTP_PORT, (int)nwErr);
        HAL_Delay(2000);
        if (RIL_DateTime_Get(&dt) == RIL_AT_SUCCESS)
        {
          _logDateTime("Post-NTP RTC", &dt);
        }
        return;
      }
    }
  }

  /* Fallback: set a manual timestamp (2026-11-29 12:00:00 UTC+03:30 = +14 qhr) */
  dt.year = 26;
  dt.month = 11;
  dt.day = 29;
  dt.hour = 12;
  dt.minute = 0;
  dt.second = 0;
  dt.localTimezone = 14;
  if (RIL_DateTime_Set(&dt) == RIL_AT_SUCCESS)
  {
    logInfo("Manual DateTime set OK");
    if (RIL_DateTime_Get(&dt) == RIL_AT_SUCCESS)
    {
      _logDateTime("Verified RTC", &dt);
    }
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

  logInfo("=== RIL_DateTime Example Starting ===");

  if (RIL_initialize(&huart1, _RIL_UrcCallback, _RIL_PowerCommandCallback, NULL) != RIL_AT_SUCCESS)
  {
    logError("RIL initialization failed");
    while (1)
    {
      HAL_Delay(1000);
    }
  }

  _runDateTimeDemo();
  uint32_t lastPrint = HAL_GetTick();
  /* USER CODE END 2 */

  while (1)
  {
    RIL_ServiceRoutine();

    if ((HAL_GetTick() - lastPrint) >= DEMO_PRINT_PERIOD_MS)
    {
      lastPrint = HAL_GetTick();
      RIL_DateTime dt = {0};
      if (RIL_DateTime_Get(&dt) == RIL_AT_SUCCESS)
      {
        _logDateTime("Current RTC", &dt);
      }
    }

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
