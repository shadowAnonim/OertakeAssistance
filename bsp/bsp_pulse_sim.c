/**
  ******************************************************************************
  * @file    bsp_pulse_sim.c
  * @brief   Подменные счётчики импульсов DF11 для хостовых тестов (S8, L2).
  ******************************************************************************
  * Тест добавляет импульсы через pulse_sim_add(); прошивка забирает их
  * через pulse_if_take() - ровно так же, как на цели, только без прерываний.
  ******************************************************************************
  */

#include <string.h>

#include "pulse_iface.h"

#include "bsp_sim_hooks.h"

static uint32_t s_pulses[PULSE_IF_WHEEL_COUNT];
static bool     s_ok;

void pulse_if_init(void)
{
  pulse_sim_reset();
  s_ok = true;
}

bool pulse_if_ok(void)
{
  return s_ok;
}

uint32_t pulse_if_take(pulse_if_wheel_t wheel)
{
  uint32_t pulses;

  if ((uint32_t)wheel >= (uint32_t)PULSE_IF_WHEEL_COUNT)
  {
    return 0U;
  }

  pulses = s_pulses[wheel];
  s_pulses[wheel] = 0U;

  return pulses;
}

void pulse_sim_reset(void)
{
  memset(s_pulses, 0, sizeof(s_pulses));
}

void pulse_sim_add(pulse_if_wheel_t wheel, uint32_t pulses)
{
  if ((uint32_t)wheel < (uint32_t)PULSE_IF_WHEEL_COUNT)
  {
    s_pulses[wheel] += pulses;
  }
}
