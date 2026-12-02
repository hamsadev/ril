/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : RIL Network & SIM Example (STM32F407ZGTx + Quectel EC200U)
 ******************************************************************************
 * Demonstrates:
 *   - SIM card status check, IMSI & ICCID query (ril_sim.h)
 *   - GSM/GPRS network registration wait + URC events (ril_network.h)
 *   - Operator name, RAT (access tech), CSQ & extended LTE signal info
 *   - APN / DNS configuration, PDP context activation & IP query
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
#include <stdbool.h>
#include <string.h>
/* USER CODE END Includes */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define DEMO_PDP_CONTEXT_ID      1u
#define DEMO_APN                 "internet"
#define DEMO_WAIT_TIMEOUT_MS     60000u
#define DEMO_POLL_INTERVAL_MS    15000u
/* USER CODE END PD */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
static volatile bool g_regChanged = false;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void _RIL_PowerCommandCallback(RIL_PowerCommand powerCmd);
static void _RIL_UrcCallback(RIL_URCInfo *info);
static const char *_simStateStr(Enum_SIMState state);
static const char *_nwStateStr(RIL_NW_State state);
static bool _waitForSimReady(uint32_t timeoutMs);
static bool _waitForNetworkReg(uint32_t timeoutMs);
static void _runNetworkSimDemo(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static const char *_simStateStr(Enum_SIMState state)
{
  switch (state)
  {
  case SIM_STAT_READY:        return "READY";
  case SIM_STAT_NOT_INSERTED: return "NOT_INSERTED";
  case SIM_STAT_PIN_REQ:      return "PIN_REQ";
  case SIM_STAT_PUK_REQ:      return "PUK_REQ";
  case SIM_STAT_BUSY:         return "BUSY";
  case SIM_STAT_NOT_READY:    return "NOT_READY";
  default:                    return "OTHER";
  }
}

static const char *_nwStateStr(RIL_NW_State state)
{
  switch (state)
  {
  case RIL_NW_State_NotRegistered:     return "NOT_REGISTERED";
  case RIL_NW_State_Registered:        return "REGISTERED_HOME";
  case RIL_NW_State_Searching:         return "SEARCHING";
  case RIL_NW_State_RegDenied:         return "DENIED";
  case RIL_NW_State_RegisteredRoaming: return "REGISTERED_ROAMING";
  default:                             return "UNKNOWN";
  }
}

static void _RIL_UrcCallback(RIL_URCInfo *info)
{
  if (info == NULL)
  {
    return;
  }

  switch (info->urcType)
  {
  case URC_CPIN:
    logInfo("URC +CPIN: %s", info->paramCount > 0 ? info->params[0].str : "?");
    break;
  case URC_CREG:
  case URC_CGREG:
  case URC_CEREG:
    g_regChanged = true;
    logInfo("URC NetReg: stat=%s", info->paramCount > 0 ? info->params[0].str : "?");
    break;
  case URC_QIND_ACT:
    logInfo("URC RAT changed: %s", info->paramCount > 1 ? info->params[1].str : "?");
    break;
  case URC_CGEREP_PDN_ACT:
    logInfo("URC PDP context activated");
    break;
  case URC_CGEREP_PDN_DEACT:
    logWarn("URC PDP context deactivated");
    break;
  default:
    break;
  }
}

static bool _waitForSimReady(uint32_t timeoutMs)
{
  uint32_t start = HAL_GetTick();
  while ((HAL_GetTick() - start) < timeoutMs)
  {
    Enum_SIMState simState = SIM_STAT_UNSPECIFIED;
    if (RIL_SIM_GetSimState(&simState) == RIL_AT_SUCCESS)
    {
      logInfo("SIM state: %s (%d)", _simStateStr(simState), (int)simState);
      if (simState == SIM_STAT_READY)
      {
        return true;
      }
      if (simState == SIM_STAT_NOT_INSERTED || simState == SIM_STAT_PIN_REQ ||
          simState == SIM_STAT_PUK_REQ)
      {
        return false;
      }
    }
    RIL_ServiceRoutine();
    HAL_Delay(1000);
  }
  return false;
}

static bool _waitForNetworkReg(uint32_t timeoutMs)
{
  uint32_t start = HAL_GetTick();
  while ((HAL_GetTick() - start) < timeoutMs)
  {
    RIL_NW_State gsmState = RIL_NW_State_Unknown;
    RIL_NW_State gprsState = RIL_NW_State_Unknown;

    if (RIL_NW_GetGSMState(&gsmState) == RIL_AT_SUCCESS &&
        RIL_NW_GetGPRSState(&gprsState) == RIL_AT_SUCCESS)
    {
      logInfo("Reg check -> GSM=%s, GPRS=%s", _nwStateStr(gsmState), _nwStateStr(gprsState));
      if (gprsState == RIL_NW_State_Registered ||
          gprsState == RIL_NW_State_RegisteredRoaming)
      {
        return true;
      }
    }

    RIL_ServiceRoutine();
    HAL_Delay(2000);
  }
  return false;
}

static void _runNetworkSimDemo(void)
{
  if (!_waitForSimReady(30000u))
  {
    logError("SIM card not ready");
    return;
  }

  char imsi[32] = {0};
  char ccid[32] = {0};
  if (RIL_SIM_GetIMSI(imsi) == RIL_AT_SUCCESS)
  {
    logInfo("SIM IMSI: %s", imsi);
  }
  if (RIL_SIM_GetCCID(ccid) == RIL_AT_SUCCESS)
  {
    logInfo("SIM CCID: %s", ccid);
  }

  RIL_NW_SetRegistrationURC(true);

  if (!_waitForNetworkReg(DEMO_WAIT_TIMEOUT_MS))
  {
    logError("Network registration timeout");
    return;
  }

  char operatorName[40] = {0};
  if (RIL_NW_GetOperator(operatorName) == RIL_AT_SUCCESS)
  {
    logInfo("Operator: %s", operatorName);
  }

  RIL_NW_AccessTech act = RIL_NW_AccessTech_GSM;
  if (RIL_NW_GetAccessTechnology(&act) == RIL_AT_SUCCESS)
  {
    logInfo("Access Tech (RAT): %d", (int)act);
  }

  uint8_t rssi = 99;
  uint8_t ber = 99;
  if (RIL_NW_GetSignalQuality(&rssi, &ber) == RIL_AT_SUCCESS)
  {
    logInfo("Signal CSQ: rssi=%u, ber=%u", rssi, ber);
  }

  RIL_NW_ExtendedSignalInfo extSig = {0};
  if (RIL_NW_GetExtendedSignalQuality(&extSig) == RIL_AT_SUCCESS)
  {
    logInfo("Extended Signal: rssi=%d, rsrp=%d, sinr=%d, rsrq=%d",
            extSig.rssi, extSig.rsrp, extSig.sinr, extSig.rsrq);
  }

  if (RIL_NW_SetAPNEx(DEMO_PDP_CONTEXT_ID, RIL_NW_AAuthType_None,
                      RIL_NW_ContextType_IPV4, DEMO_APN, NULL, NULL) != RIL_AT_SUCCESS)
  {
    logError("Failed to configure APN '%s'", DEMO_APN);
    return;
  }

  if (RIL_NW_OpenPDPContext(DEMO_PDP_CONTEXT_ID) != RIL_AT_SUCCESS)
  {
    logError("Failed to open PDP context %u", DEMO_PDP_CONTEXT_ID);
    return;
  }

  RIL_NW_SetDNS(DEMO_PDP_CONTEXT_ID, "8.8.8.8", "1.1.1.1");

  uint8_t ipStatus = 0;
  if (RIL_NW_GetIPStatus(&ipStatus) == RIL_AT_SUCCESS)
  {
    logInfo("PDP IP status: %u", ipStatus);
  }

  char ipAddr[32] = {0};
  if (RIL_NW_GetIP(ipAddr) == RIL_AT_SUCCESS)
  {
    logInfo("Assigned IP: %s", ipAddr);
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

  logInfo("=== RIL_Network_SIM Example Starting ===");

  if (RIL_initialize(&huart1, _RIL_UrcCallback, _RIL_PowerCommandCallback, NULL) != RIL_AT_SUCCESS)
  {
    logError("RIL initialization failed");
    while (1)
    {
      HAL_Delay(1000);
    }
  }

  _runNetworkSimDemo();
  uint32_t lastPoll = HAL_GetTick();
  /* USER CODE END 2 */

  while (1)
  {
    RIL_ServiceRoutine();

    if (g_regChanged)
    {
      g_regChanged = false;
      RIL_NW_State gprsState = RIL_NW_State_Unknown;
      if (RIL_NW_GetGPRSState(&gprsState) == RIL_AT_SUCCESS)
      {
        logInfo("Updated GPRS state: %s", _nwStateStr(gprsState));
      }
    }

    if ((HAL_GetTick() - lastPoll) >= DEMO_POLL_INTERVAL_MS)
    {
      lastPoll = HAL_GetTick();
      uint8_t rssi = 99;
      uint8_t ber = 99;
      if (RIL_NW_GetSignalQuality(&rssi, &ber) == RIL_AT_SUCCESS)
      {
        logInfo("Periodic CSQ: rssi=%u, ber=%u", rssi, ber);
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
