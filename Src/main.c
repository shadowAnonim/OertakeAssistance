/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* USER CODE BEGIN Includes */
#include <stdio.h>

#include "app.h"
#include "time_iface.h"
#include "uart_iface.h"
/* USER CODE END Includes */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define HEARTBEAT_PERIOD_MS   1000U   /* период строки "HB" в журнале, мс */
/* USER CODE END PD */

/* USER CODE BEGIN PV */
static uint8_t g_clock_fallback = 0U; /* 1 - тактирование от HSI 16 МГц */
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void SystemClock_Config_HSI(void);

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* Перенаправление printf в журнал (USART1) - через интерфейс uart_iface. */
int __io_putchar(int ch)
{
  uint8_t byte = (uint8_t)ch;

  uart_if_write(UART_IF_LOG, &byte, 1U);

  return ch;
}
/* USER CODE END 0 */

/**
  * @brief  Точка входа.
  * @retval int
  */
int main(void)
{
  /* USER CODE BEGIN 1 */
  uint32_t now = 0U;
  uint32_t next_heartbeat = 0U;
  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/
  HAL_Init();

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN 2 */
  /* Интерфейсы, BSP и шаг 10 мс (этап S2). */
  app_init();

  printf("\r\nBOOT %s SYSCLK=%lu CLK=%s STEP=%ums\r\n",
         FW_VERSION,
         (unsigned long)HAL_RCC_GetSysClockFreq(),
         (g_clock_fallback != 0U) ? "HSI16" : "HSE-PLL",
         (unsigned)TIME_IF_STEP_MS);

  next_heartbeat = HAL_GetTick() + HEARTBEAT_PERIOD_MS;

  /* Infinite loop */
  while (1)
  {
    /* Шаги алгоритма: 100 раз в секунду по 10 мс. */
    app_poll();

    now = HAL_GetTick();

    if ((int32_t)(now - next_heartbeat) >= 0)
    {
      next_heartbeat = now + HEARTBEAT_PERIOD_MS;
      printf("HB %lu\r\n", (unsigned long)now);
    }
  }
  /* USER CODE END 2 */
}

/**
  * @brief  Тактирование: HSE 8 МГц -> PLL 168 МГц.
  * @note   Если HSE/PLL не поднялись (например, в эмуляторе нет кварца),
  *         включается резервный режим HSI 16 МГц без PLL.
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /* Регулятор напряжения Scale1 - обязательное условие для 168 МГц */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_RCC_SYSCFG_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /* Основной вариант: HSE 8 МГц -> PLL 168 МГц */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 8U;
  RCC_OscInitStruct.PLL.PLLN = 336U;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 7U;

  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) == HAL_OK)
  {
    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) == HAL_OK)
    {
      return;
    }
  }

  /* Резерв: HSI 16 МГц без PLL */
  SystemClock_Config_HSI();
}

/**
  * @brief  Резервное тактирование от внутреннего HSI 16 МГц.
  * @retval None
  */
static void SystemClock_Config_HSI(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_OFF;

  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                              | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK)
  {
    Error_Handler();
  }

  g_clock_fallback = 1U;
}

/**
  * @brief  Неустранимая ошибка: останов с запрещёнными прерываниями.
  * @retval None
  */
void Error_Handler(void)
{
  __disable_irq();
  while (1)
  {
  }
}

