/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "stm32f4xx_it.h"

/* HAL-структуры периферии, прерывания которой обслуживаются здесь. */
extern TIM_HandleTypeDef htim6;
extern CAN_HandleTypeDef hcan1;

/* Private variables ---------------------------------------------------------*/
volatile uint32_t g_hardfault_count = 0U;

/* Cortex-M4 processor exceptions --------------------------------------------*/

void NMI_Handler(void)
{
  while (1)
  {
  }
}

void HardFault_Handler(void)
{
  g_hardfault_count++;

  __disable_irq();
  while (1)
  {
  }
}

void MemManage_Handler(void)
{
  while (1)
  {
  }
}

void BusFault_Handler(void)
{
  while (1)
  {
  }
}

void UsageFault_Handler(void)
{
  while (1)
  {
  }
}

void SVC_Handler(void)
{
}

void DebugMon_Handler(void)
{
}

void PendSV_Handler(void)
{
}

void SysTick_Handler(void)
{
  HAL_IncTick();
}

/* Peripheral interrupt handlers ---------------------------------------------*/

void USART1_IRQHandler(void)
{
}

/**
  * @brief  Приём кадра CAN1 в FIFO0 (LWS): кадр складывается в очередь.
  */
void CAN1_RX0_IRQHandler(void)
{
  HAL_CAN_IRQHandler(&hcan1);
}

/**
  * @brief  Шаг 10 мс: HAL вызывает HAL_TIM_PeriodElapsedCallback (bsp_tim_hal.c).
  */
void TIM6_DAC_IRQHandler(void)
{
  HAL_TIM_IRQHandler(&htim6);
}

/**
  * @brief  Фронты DF11 на PA0..PA3 (EXTI0..EXTI3): счёт импульсов в
  *         HAL_GPIO_EXTI_Callback (bsp_pulse_hal.c).
  */
void EXTI0_IRQHandler(void)
{
  HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_0);
}

void EXTI1_IRQHandler(void)
{
  HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_1);
}

void EXTI2_IRQHandler(void)
{
  HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_2);
}

void EXTI3_IRQHandler(void)
{
  HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_3);
}
