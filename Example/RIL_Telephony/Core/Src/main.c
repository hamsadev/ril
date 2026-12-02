/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : RIL Telephony Example (STM32F407ZGTx + Quectel EC200U)
 ******************************************************************************
 * Demonstrates:
 *   - Enabling Caller ID (+CLIP) & Ring (+CRING) URC notifications
 *   - Answering incoming voice calls (RIL_Telephony_Answer) and hanging up
 *   - Optional outgoing voice call (RIL_Telephony_Dial + RIL_Telephony_Hangup)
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
#include "ril_telephony.h"
#include <stdbool.h>
#include <string.h>
/* USER CODE END Includes */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define DEMO_DIAL_ON_BOOT    0  /* Set to 1 and update DEMO_PHONE_NUMBER to place a test call */
#define DEMO_PHONE_NUMBER    "10086"
#define DEMO_AUTO_ANSWER_MS  5000u
/* USER CODE END PD */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
static volatile bool g_incomingRing = false;
static volatile bool g_inCall = false;
static volatile uint32_t g_lastHangupTick = 0;
static char g_callerNumber[PHONE_NUMBER_MAX_LEN] = {0};
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void _RIL_PowerCommandCallback(RIL_PowerCommand powerCmd);
static void _RIL_UrcCallback(RIL_URCInfo *info);
static bool _waitSimAndGsm(uint32_t timeoutMs);
static void _runTelephonyDemo(void);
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
  case URC_CRING:
    logInfo("URC +CRING: incoming call (%s)", info->paramCount > 0 ? info->params[0].str : "VOICE");
    if (!g_inCall && (g_lastHangupTick == 0u || (HAL_GetTick() - g_lastHangupTick) > 2500u))
    {
      g_incomingRing = true;
    }
    break;
  case URC_CLIP:
    if (info->paramCount > 0)
    {
      snprintf(g_callerNumber, sizeof(g_callerNumber), "%.*s",
               (int)(sizeof(g_callerNumber) - 1u), info->params[0].str);
      logInfo("URC +CLIP: caller=%s", g_callerNumber);
    }
    if (!g_inCall && (g_lastHangupTick == 0u || (HAL_GetTick() - g_lastHangupTick) > 2500u))
    {
      g_incomingRing = true;
    }
    break;
  case URC_COLP:
    logInfo("URC +COLP: remote connected (%s)", info->paramCount > 0 ? info->params[0].str : "");
    break;
  default:
    break;
  }
}

static bool _waitSimAndGsm(uint32_t timeoutMs)
{
  uint32_t start = HAL_GetTick();
  while ((HAL_GetTick() - start) < timeoutMs)
  {
    Enum_SIMState sim = SIM_STAT_UNSPECIFIED;
    RIL_NW_State gsm = RIL_NW_State_Unknown;
    if (RIL_SIM_GetSimState(&sim) == RIL_AT_SUCCESS && sim == SIM_STAT_READY &&
        RIL_NW_GetGSMState(&gsm) == RIL_AT_SUCCESS &&
        (gsm == RIL_NW_State_Registered || gsm == RIL_NW_State_RegisteredRoaming))
    {
      return true;
    }
    RIL_ServiceRoutine();
    HAL_Delay(1500);
  }
  return false;
}

static void _runTelephonyDemo(void)
{
  if (!_waitSimAndGsm(45000u))
  {
    logError("SIM or GSM network not ready");
    return;
  }

  /* Enable +CLIP and +CRING URCs on the modem */
  RIL_SendATCmd(RIL_STR("AT+CLIP=1"), NULL, NULL, 1000);
  RIL_SendATCmd(RIL_STR("AT+CRC=1"), NULL, NULL, 1000);

#if DEMO_DIAL_ON_BOOT
  /* Give EC200U VoLTE/IMS or CSFB a brief settle window after +CREG */
  for (uint32_t w = 0; w < 50u; w++)
  {
    RIL_ServiceRoutine();
    HAL_Delay(100);
  }
  Enum_CallState callState = CALL_STATE_ERROR;
  RIL_ATSndError dialRes = RIL_AT_FAILED;
  for (uint32_t attempt = 1u; attempt <= 2u; attempt++)
  {
    logInfo("Dialing %s (attempt %lu/2)...", DEMO_PHONE_NUMBER, (unsigned long)attempt);
    dialRes = RIL_Telephony_Dial(0, DEMO_PHONE_NUMBER, &callState);
    if (dialRes == RIL_AT_SUCCESS)
    {
      break;
    }
    logWarn("Dial attempt %lu failed (err=%d, at_err=%u)", (unsigned long)attempt,
            (int)dialRes, RIL_AT_GetErrCode());
    for (uint32_t d = 0; d < 20u; d++)
    {
      RIL_ServiceRoutine();
      HAL_Delay(100);
    }
  }
  if (dialRes == RIL_AT_SUCCESS)
  {
    logInfo("Dial result: %d", (int)callState);
    if (callState == CALL_STATE_OK)
    {
      HAL_Delay(10000);
      RIL_Telephony_Hangup();
      logInfo("Call hung up");
    }
  }
  else
  {
    logError("RIL_Telephony_Dial failed");
  }
#else
  logInfo("DEMO_DIAL_ON_BOOT=0 (waiting for incoming call +CLIP/+CRING)");
#endif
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

  logInfo("=== RIL_Telephony Example Starting ===");

  if (RIL_initialize(&huart1, _RIL_UrcCallback, _RIL_PowerCommandCallback, NULL) != RIL_AT_SUCCESS)
  {
    logError("RIL initialization failed");
    while (1)
    {
      HAL_Delay(1000);
    }
  }

  _runTelephonyDemo();
  /* USER CODE END 2 */

  while (1)
  {
    RIL_ServiceRoutine();

    if (g_incomingRing)
    {
      uint32_t clipWaitStart = HAL_GetTick();
      while (g_callerNumber[0] == '\0' && (HAL_GetTick() - clipWaitStart) < 350u)
      {
        RIL_ServiceRoutine();
        HAL_Delay(20);
      }
      g_inCall = true;
      g_incomingRing = false;
      int32_t ansResult = CALL_STATE_ERROR;
      logInfo("Answering incoming call from %s...",
              g_callerNumber[0] != '\0' ? g_callerNumber : "unknown");

      if (RIL_Telephony_Answer(&ansResult) == RIL_AT_SUCCESS && ansResult == CALL_STATE_OK)
      {
        logInfo("Call active, holding for %u ms...", DEMO_AUTO_ANSWER_MS);
        uint32_t holdStart = HAL_GetTick();
        while ((HAL_GetTick() - holdStart) < DEMO_AUTO_ANSWER_MS)
        {
          RIL_ServiceRoutine();
          HAL_Delay(50);
        }
        RIL_Telephony_Hangup();
        logInfo("Incoming call hung up");
      }
      else
      {
        logWarn("Answer failed (state=%ld)", (long)ansResult);
      }
      g_lastHangupTick = HAL_GetTick();
      g_inCall = false;
      g_incomingRing = false;
      g_callerNumber[0] = '\0';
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
