/**
  ******************************************************************************
  * @file    bsp_iwdg_hal.c
  * @brief   Сторожевой таймер IWDG на STM32F407 (этап S2).
  ******************************************************************************
  * IWDG тактируется от LSI 32 кГц. Предделитель 32 даёт 1 кГц, reload 250 -
  * сброс через 250 мс без "кормления". В S2 драйвер только готовится:
  * bsp_iwdg_start() вызывается на этапе S9 вместе с политикой отказов.
  ******************************************************************************
  */

#include "main.h"

#include "bsp_iwdg.h"

IWDG_HandleTypeDef hiwdg = { .Instance = IWDG };

static bool s_started;

void bsp_iwdg_start(void)
{
  hiwdg.Instance = IWDG;
  hiwdg.Init.Prescaler = IWDG_PRESCALER_32;
  hiwdg.Init.Reload = (BSP_IWDG_PERIOD_MS * 32U) / 1000U;   /* 250 */

  s_started = (HAL_IWDG_Init(&hiwdg) == HAL_OK);
}

void bsp_iwdg_kick(void)
{
  /* До запуска сторожа кормить нечего - обращений к регистрам нет. */
  if (!s_started)
  {
    return;
  }

  (void)HAL_IWDG_Refresh(&hiwdg);
}

bool bsp_iwdg_started(void)
{
  return s_started;
}
