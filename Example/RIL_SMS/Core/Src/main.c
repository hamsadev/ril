/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : RIL SMS Example (STM32F407ZGTx + Quectel EC200U)
 ******************************************************************************
 * Demonstrates:
 *   - Configuring SMS storage ("SM") and querying used/total slots
 *   - Sending Text-mode SMS via RIL_SMS_SendSMS_Text()
 *   - Handling incoming +CMTI URC notifications in RIL_ServiceRoutine()
 *   - Reading incoming SMS via RIL_SMS_ReadSMS_Text() and deleting processed SMS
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
#include "ril_sms.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
/* USER CODE END Includes */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define DEMO_SEND_ON_BOOT    0  /* Set to 1 and update DEMO_TARGET_NUMBER to send an SMS on startup */
#define DEMO_TARGET_NUMBER   "+1234567890"
#define DEMO_SMS_TEXT        "Hello from STM32F407 + Quectel EC200U RIL!"
/* USER CODE END PD */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
static volatile bool g_hasIncomingSms = false;
static volatile uint32_t g_incomingSmsIndex = 0u;
static ST_RIL_SMS_TextInfo g_smsTextInfo;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void _RIL_PowerCommandCallback(RIL_PowerCommand powerCmd);
static void _RIL_UrcCallback(RIL_URCInfo *info);
static bool _waitSimAndNetwork(uint32_t timeoutMs);
static void _processIncomingSms(uint32_t index);
static void _runSmsDemo(void);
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
  case URC_CMTI:
    /* Format: +CMTI: "SM",<index> */
    if (info->paramCount >= 2)
    {
      g_incomingSmsIndex = (uint32_t)strtoul(info->params[1].str, NULL, 10);
      g_hasIncomingSms = true;
      logInfo("URC +CMTI: new SMS in %s at index %lu",
              info->params[0].str, (unsigned long)g_incomingSmsIndex);
    }
    break;
  case URC_QIND_SMS_DONE:
    logInfo("URC: SMS subsystem initialized");
    break;
  case URC_QIND_SMSFULL:
    logWarn("URC: SMS storage full!");
    break;
  default:
    break;
  }
}

static bool _waitSimAndNetwork(uint32_t timeoutMs)
{
  uint32_t start = HAL_GetTick();
  while ((HAL_GetTick() - start) < timeoutMs)
  {
    Enum_SIMState simState = SIM_STAT_UNSPECIFIED;
    RIL_NW_State gsmState = RIL_NW_State_Unknown;

    if (RIL_SIM_GetSimState(&simState) == RIL_AT_SUCCESS && simState == SIM_STAT_READY &&
        RIL_NW_GetGSMState(&gsmState) == RIL_AT_SUCCESS &&
        (gsmState == RIL_NW_State_Registered || gsmState == RIL_NW_State_RegisteredRoaming))
    {
      return true;
    }

    RIL_ServiceRoutine();
    HAL_Delay(1500);
  }
  return false;
}

static void _processIncomingSms(uint32_t index)
{
  static ST_RIL_SMS_PDUInfo pduInfo;
  memset(&pduInfo, 0, sizeof(pduInfo));
  if (RIL_SMS_ReadSMS_PDU(index, &pduInfo) == RIL_AT_SUCCESS)
  {
    logInfo("SMS[%lu] Raw PDU status=%u len=%lu",
            (unsigned long)index, pduInfo.status, (unsigned long)pduInfo.length);
  }

  memset(&g_smsTextInfo, 0, sizeof(g_smsTextInfo));
  int32_t res = RIL_SMS_ReadSMS_Text(index, LIB_SMS_CHARSET_GSM, &g_smsTextInfo);
  bool isUcs2Fallback = false;
  if (res != RIL_AT_SUCCESS)
  {
    memset(&g_smsTextInfo, 0, sizeof(g_smsTextInfo));
    res = RIL_SMS_ReadSMS_Text(index, LIB_SMS_CHARSET_UCS2, &g_smsTextInfo);
    isUcs2Fallback = (res == RIL_AT_SUCCESS);
  }
  if (res != RIL_AT_SUCCESS)
  {
    logError("Failed to read SMS[%lu] (err=%ld)", (unsigned long)index, (long)res);
    return;
  }

  if (g_smsTextInfo.type == LIB_SMS_PDU_TYPE_DELIVER)
  {
    ST_RIL_SMS_DeliverParam *d = &g_smsTextInfo.param.deliverParam;
    if (isUcs2Fallback)
    {
      logInfo("SMS[%lu] From: %s | Time: %s | UCS2 Len: %lu bytes",
              (unsigned long)index, d->oa, d->scts, (unsigned long)d->length);
    }
    else
    {
      logInfo("SMS[%lu] From: %s | Time: %s | Len: %lu | Body: %.*s",
              (unsigned long)index, d->oa, d->scts, (unsigned long)d->length,
              (int)d->length, (const char *)d->data);
    }
  }
  else
  {
    logInfo("SMS[%lu] Type=%u Status=%u", (unsigned long)index,
            g_smsTextInfo.type, g_smsTextInfo.status);
  }

  if (RIL_SMS_DeleteSMS(index, RIL_SMS_DEL_INDEXED_MSG) == RIL_AT_SUCCESS)
  {
    logInfo("Deleted SMS[%lu]", (unsigned long)index);
  }
}

static bool _sendRawPduDemo(const char *targetNumber, const char *text, uint32_t *msgRef)
{
  static LIB_SMS_PDUParamStruct pduParam;
  static LIB_SMS_PDUInfoStruct pduInfo;
  static char pduHex[LIB_SMS_PDU_BUF_MAX_LEN * 2 + 4];
  memset(&pduParam, 0, sizeof(pduParam));
  memset(&pduInfo, 0, sizeof(pduInfo));
  memset(pduHex, 0, sizeof(pduHex));

  pduParam.uFO = LIB_SMS_DEFAULT_FO_IN_SUBMIT_PDU;
  const char *digits = (targetNumber[0] == '+') ? (targetNumber + 1) : targetNumber;
  size_t numLen = strlen(digits);
  if (numLen == 0u || numLen > LIB_SMS_PHONE_NUMBER_MAX_LEN)
  {
    return false;
  }
  pduParam.sParam.sSubmitParam.sDA.uType =
      (targetNumber[0] == '+') ? LIB_SMS_PHONE_NUMBER_TYPE_INTERNATIONAL
                               : LIB_SMS_PHONE_NUMBER_TYPE_NATIONAL;
  pduParam.sParam.sSubmitParam.sDA.uLen = (uint8_t)numLen;
  memcpy(pduParam.sParam.sSubmitParam.sDA.aNumber, digits, numLen);

  pduParam.sParam.sSubmitParam.uPID = LIB_SMS_PDU_DEFAULT_PID;
  LIB_SMS_SET_DEFAULT_DCS_IN_SUBMIT_PDU(LIB_SMS_CHARSET_GSM, pduParam.sParam.sSubmitParam.uDCS);
  pduParam.sParam.sSubmitParam.sVP.uRelative = LIB_SMS_SUBMIT_PDU_DEFAULT_VP_RELATIVE;

  uint16_t udLen = sizeof(pduParam.sParam.sSubmitParam.sUserData.aUserData);
  if (!LIB_SMS_ConvCharSetToAlpha(LIB_SMS_CHARSET_GSM, (uint8_t *)text, (uint16_t)strlen(text),
                                  pduParam.sParam.sSubmitParam.uDCS,
                                  pduParam.sParam.sSubmitParam.sUserData.aUserData, &udLen))
  {
    return false;
  }
  pduParam.sParam.sSubmitParam.sUserData.uLen = udLen;

  if (!LIB_SMS_EncodeSubmitPDU(&pduParam, &pduInfo))
  {
    return false;
  }

  uint16_t hexLen = (uint16_t)(sizeof(pduHex) - 1u);
  if (!LIB_SMS_ConvHexOctToHexStr(pduInfo.aPDUOct, pduInfo.uLen, pduHex, &hexLen))
  {
    return false;
  }
  pduHex[hexLen] = '\0';

  return (RIL_SMS_SendSMS_PDU(pduHex, hexLen, msgRef) == RIL_AT_SUCCESS);
}

static void _runSmsDemo(void)
{
  if (!_waitSimAndNetwork(45000u))
  {
    logError("SIM or GSM network not ready");
    return;
  }

  /* Enable +CMTI URC notifications on the modem */
  RIL_SendATCmd(RIL_STR("AT+CNMI=2,1,0,1,0"), NULL, NULL, 1000);

  uint32_t used = 0;
  uint32_t total = 0;
  uint8_t currMem = 0;

  /* 1. Select SM storage and clear it before starting */
  if (RIL_SMS_SetStorage(RIL_SMS_STORAGE_TYPE_SM, &used, &total) == RIL_AT_SUCCESS)
  {
    logInfo("SMS Storage (SM) initial: used=%lu, total=%lu", (unsigned long)used, (unsigned long)total);
    if (used > 0u)
    {
      if (RIL_SMS_DeleteSMS(1, RIL_SMS_DEL_ALL_MSG) == RIL_AT_SUCCESS)
      {
        logInfo("Cleared all SMS in SM storage");
      }
      else
      {
        logWarn("Failed to clear SM storage (err=%u)", RIL_AT_GetErrCode());
      }
    }
    if (RIL_SMS_GetStorage(&currMem, &used, &total) == RIL_AT_SUCCESS)
    {
      logInfo("SMS Storage (SM) ready: mem=%u (%lu/%lu)", currMem, (unsigned long)used, (unsigned long)total);
    }
  }

  /* 2. Verify ME (modem internal) and MT (combined) storage modes */
  if (RIL_SMS_SetStorage(RIL_SMS_STORAGE_TYPE_ME, &used, &total) == RIL_AT_SUCCESS &&
      RIL_SMS_GetStorage(&currMem, &used, &total) == RIL_AT_SUCCESS)
  {
    logInfo("SMS Storage (ME): mem=%u (%lu/%lu)", currMem, (unsigned long)used, (unsigned long)total);
  }
  else
  {
    logWarn("SMS Storage (ME) unavailable");
  }

  if (RIL_SMS_SetStorage(RIL_SMS_STORAGE_TYPE_MT, &used, &total) == RIL_AT_SUCCESS &&
      RIL_SMS_GetStorage(&currMem, &used, &total) == RIL_AT_SUCCESS)
  {
    logInfo("SMS Storage (MT): mem=%u (%lu/%lu)", currMem, (unsigned long)used, (unsigned long)total);
  }
  else
  {
    logWarn("SMS Storage (MT) unavailable");
  }

  /* Switch back to clean SM storage for incoming +CMTI reception */
  if (RIL_SMS_SetStorage(RIL_SMS_STORAGE_TYPE_SM, &used, &total) == RIL_AT_SUCCESS)
  {
    logInfo("Active SMS Storage (SM): used=%lu, total=%lu", (unsigned long)used, (unsigned long)total);
  }

#if DEMO_SEND_ON_BOOT
  uint32_t msgRef = 0;
  char number[] = DEMO_TARGET_NUMBER;
  char body[] = DEMO_SMS_TEXT;

  /* Mode 1: Text SMS with GSM 7-bit charset */
  int32_t sendRes = RIL_SMS_SendSMS_Text(number, (uint8_t)strlen(number), LIB_SMS_CHARSET_GSM,
                                         (uint8_t *)body, (uint32_t)strlen(body), &msgRef);
  if (sendRes == RIL_AT_SUCCESS)
  {
    logInfo("SMS [Text GSM] sent successfully (mr=%lu)", (unsigned long)msgRef);
  }
  else
  {
    logError("SMS [Text GSM] failed (%ld, AT err=%u)", (long)sendRes, RIL_AT_GetErrCode());
  }

  /* Mode 2: Text SMS with UCS2 (UTF-16BE: "RIL UCS2 سلام") */
  static const uint8_t ucs2Msg[] = {
      0x00, 'R', 0x00, 'I', 0x00, 'L', 0x00, ' ',
      0x00, 'U', 0x00, 'C', 0x00, 'S', 0x00, '2', 0x00, ' ',
      0x06, 0x33, 0x06, 0x44, 0x06, 0x27, 0x06, 0x45
  };
  sendRes = RIL_SMS_SendSMS_Text(number, (uint8_t)strlen(number), LIB_SMS_CHARSET_UCS2,
                                 (uint8_t *)ucs2Msg, sizeof(ucs2Msg), &msgRef);
  if (sendRes == RIL_AT_SUCCESS)
  {
    logInfo("SMS [Text UCS2] sent successfully (mr=%lu)", (unsigned long)msgRef);
  }
  else
  {
    logError("SMS [Text UCS2] failed (%ld, AT err=%u)", (long)sendRes, RIL_AT_GetErrCode());
  }

  /* Mode 3: Raw PDU SMS via RIL_SMS_SendSMS_PDU */
  if (_sendRawPduDemo(number, "Hello via RIL_SMS_SendSMS_PDU!", &msgRef))
  {
    logInfo("SMS [Raw PDU] sent successfully (mr=%lu)", (unsigned long)msgRef);
  }
  else
  {
    logError("SMS [Raw PDU] failed (AT err=%u)", RIL_AT_GetErrCode());
  }
#else
  logInfo("DEMO_SEND_ON_BOOT=0 (waiting for incoming +CMTI SMS URCs)");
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

  logInfo("=== RIL_SMS Example Starting ===");

  if (RIL_initialize(&huart1, _RIL_UrcCallback, _RIL_PowerCommandCallback, NULL) != RIL_AT_SUCCESS)
  {
    logError("RIL initialization failed");
    while (1)
    {
      HAL_Delay(1000);
    }
  }

  _runSmsDemo();
  /* USER CODE END 2 */

  while (1)
  {
    RIL_ServiceRoutine();

    if (g_hasIncomingSms)
    {
      uint32_t idx = g_incomingSmsIndex;
      g_hasIncomingSms = false;
      _processIncomingSms(idx);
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
