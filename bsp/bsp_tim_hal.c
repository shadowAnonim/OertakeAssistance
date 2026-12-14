/**
  ******************************************************************************
  * @file    bsp_tim_hal.c
  * @brief   Источник шага 10 мс на STM32F407 (этап S2).
  ******************************************************************************
  * Два независимых источника времени:
  *   SysTick 1 кГц (HAL_GetTick) - основной для шага 10 мс: он же обслуживает
  *     все таймауты HAL, поэтому шаг совпадает с "официальным" временем;
  *   TIM6 100 Гц - аппаратный метроном (APB1 42 МГц, предделитель до 1 МГц,
  *     период 10000). Сейчас используется как контрольный счётчик: в S9 по
  *     остановке его прерываний можно обнаруживать отказ тактирования.
  *
  * Почему шаг не по TIM6: в эмуляторе Renode таймер имеет самостоятельную
  * частоту (10 МГц), а не PCLK1, поэтому его 100 Гц не совпадают с моделью
  * времени. Привязка шага к HAL_GetTick даёт одинаковое поведение на хосте,
  * в эмуляторе и на плате (на железе SysTick - ровно 1 кГц).
  ******************************************************************************
  */

#include "main.h"

#include "time_iface.h"

/* Частота счёта TIM6 после предделителя, Гц. */
#define TIM6_TICK_HZ       1000000UL

/* Тиков на один шаг алгоритма: 1 МГц * 10 мс = 10000. */
#define TIM6_PERIOD_TICKS  (TIM6_TICK_HZ / (1000UL / TIME_IF_STEP_MS))

TIM_HandleTypeDef htim6;

/* Число прерываний TIM6: диагностика тактирования (S9). */
volatile uint32_t g_tim6_irq_count = 0U;

static uint32_t s_soft_ms;

void time_if_init(void)
{
  s_soft_ms = HAL_GetTick();

  htim6.Instance = TIM6;
  htim6.Init.Prescaler = ((HAL_RCC_GetPCLK1Freq() * 2UL) / TIM6_TICK_HZ) - 1UL;
  htim6.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim6.Init.Period = TIM6_PERIOD_TICKS - 1UL;
  htim6.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim6.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;

  if (HAL_TIM_Base_Init(&htim6) == HAL_OK)
  {
    (void)HAL_TIM_Base_Start_IT(&htim6);
  }
}

uint32_t time_if_now_ms(void)
{
  return HAL_GetTick();
}

bool time_if_take_tick(void)
{
  if ((uint32_t)(HAL_GetTick() - s_soft_ms) < TIME_IF_STEP_MS)
  {
    return false;
  }

  /* Пропущенные шаги (цикл тормозил) отдаются по одному на вызов. */
  s_soft_ms += TIME_IF_STEP_MS;

  return true;
}

/**
  * @brief  Прерывание обновления TIM6: только счётчик для диагностики.
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM6)
  {
    g_tim6_irq_count++;
  }
}

