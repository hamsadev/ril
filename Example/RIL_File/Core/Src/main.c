/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : RIL File/UFS Example (STM32F407ZGTx + Quectel EC200U)
 ******************************************************************************
 * Demonstrates:
 *   - Querying UFS free/total space & RAM free memory (ril_file.h)
 *   - Creating directories, uploading & listing files (Mkdir, Upload, List)
 *   - Random-access binary open/write/position/seek/read/close (including "OK" bytes)
 *   - Streaming file download and cleanup (Download, Delete, Rmdir)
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
#include "ril_file.h"
#include <stdbool.h>
#include <string.h>
/* USER CODE END Includes */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define DEMO_DIR_NAME   "ril_demo"
#define DEMO_TEXT_FILE  "ril_demo/hello.txt"
#define DEMO_BIN_FILE   "UFS:bin_test.dat"
/* USER CODE END PD */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void _RIL_PowerCommandCallback(RIL_PowerCommand powerCmd);
static void _fileListCb(const char *name, uint32_t size, void *ctx);
static void _fileDownloadCb(const uint8_t *blk, uint32_t len, void *ctx);
static void _runFileDemo(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static void _fileListCb(const char *name, uint32_t size, void *ctx)
{
  (void)ctx;
  logInfo("  [FILE] %s (%lu bytes)", name, (unsigned long)size);
}

static void _fileDownloadCb(const uint8_t *blk, uint32_t len, void *ctx)
{
  (void)ctx;
  logInfo("  [DWL chunk %lu B] %.*s", (unsigned long)len, (int)len, (const char *)blk);
}

static void _runFileDemo(void)
{
  uint32_t freeBytes = 0;
  uint32_t totalBytes = 0;
  if (RIL_FILE_GetSpace("UFS", &freeBytes, &totalBytes) == RIL_FILE_OK)
  {
    logInfo("UFS Space: free=%lu B, total=%lu B",
            (unsigned long)freeBytes, (unsigned long)totalBytes);
  }

  uint32_t freeMem = 0;
  if (RIL_FILE_GetFree(&freeMem) == RIL_FILE_OK)
  {
    logInfo("Modem free memory: %lu B", (unsigned long)freeMem);
  }

  /* 1. Directory + Upload + List + Download */
  RIL_FILE_Mkdir(DEMO_DIR_NAME);

  const char *greeting = "Hello Quectel UFS from STM32F407 RIL!\r\n";
  if (RIL_FILE_Upload(DEMO_TEXT_FILE, (const uint8_t *)greeting,
                      (uint32_t)strlen(greeting), 10, true) == RIL_FILE_OK)
  {
    logInfo("Uploaded %s", DEMO_TEXT_FILE);
  }

  logInfo("Listing %s/*:", DEMO_DIR_NAME);
  RIL_FILE_List(DEMO_DIR_NAME "/*", _fileListCb, NULL);

  logInfo("Downloading %s:", DEMO_TEXT_FILE);
  RIL_FILE_Download(DEMO_TEXT_FILE, _fileDownloadCb, NULL, 10);

  /* 2. Random-access binary write/seek/read (verifying binary payload with 'OK') */
  const uint8_t txPayload[] = {0x01, 0x02, 'O', 'K', '\r', '\n', 0xAA, 0x55};
  uint8_t rxPayload[sizeof(txPayload)] = {0};

  RIL_FILE_Handle fh = -1;
  if (RIL_FILE_Open(DEMO_BIN_FILE, RIL_FILE_MODE_CREATE_CLR, &fh) == RIL_FILE_OK)
  {
    uint32_t wrote = 0;
    uint32_t pos = 0;
    uint32_t actualRead = 0;

    if (RIL_FILE_Write(fh, txPayload, sizeof(txPayload), &wrote) == RIL_FILE_OK)
    {
      logInfo("Wrote %lu binary bytes to %s", (unsigned long)wrote, DEMO_BIN_FILE);
    }

    if (RIL_FILE_Position(fh, &pos) == RIL_FILE_OK)
    {
      logInfo("File position after write: %lu", (unsigned long)pos);
    }

    if (RIL_FILE_Seek(fh, 0, 0) == RIL_FILE_OK &&
        RIL_FILE_Read(fh, rxPayload, sizeof(rxPayload), &actualRead) == RIL_FILE_OK)
    {
      bool match = (actualRead == sizeof(txPayload)) &&
                   (memcmp(txPayload, rxPayload, sizeof(txPayload)) == 0);
      logInfo("Read %lu binary bytes, verify=%s",
              (unsigned long)actualRead, match ? "MATCH" : "MISMATCH");
    }

    RIL_FILE_Close(fh);
  }
  else
  {
    logError("Failed to open %s", DEMO_BIN_FILE);
  }

  uint32_t fileSize = 0;
  if (RIL_FILE_Size(DEMO_BIN_FILE, &fileSize) == RIL_FILE_OK)
  {
    logInfo("%s size = %lu B", DEMO_BIN_FILE, (unsigned long)fileSize);
  }

  /* 3. Cleanup demo files */
  RIL_FILE_Delete(DEMO_BIN_FILE);
  RIL_FILE_Delete(DEMO_TEXT_FILE);
  RIL_FILE_Rmdir(DEMO_DIR_NAME, true);
  logInfo("File demo cleanup complete");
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

  logInfo("=== RIL_File Example Starting ===");

  if (RIL_initialize(&huart1, NULL, _RIL_PowerCommandCallback, NULL) != RIL_AT_SUCCESS)
  {
    logError("RIL initialization failed");
    while (1)
    {
      HAL_Delay(1000);
    }
  }

  _runFileDemo();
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
