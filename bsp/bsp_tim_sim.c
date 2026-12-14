/**
  ******************************************************************************
  * @file    bsp_tim_sim.c
  * @brief   Виртуальное время для хостовых тестов (этап S2, уровень L2).
  ******************************************************************************
  * Время двигает только тест через time_sim_advance_ms(); шаги по 10 мс
  * накапливаются и отдаются через time_if_take_tick() в том же порядке,
  * что и на цели. Никакого ожидания в реальном времени нет.
  ******************************************************************************
  */

#include "time_iface.h"

#include "bsp_sim_hooks.h"

static uint32_t s_now_ms;            /* виртуальное время от старта          */
static uint32_t s_acc_ms;            /* остаток, не набравший шаг 10 мс      */
static uint32_t s_pending_steps;     /* накопленные, но ещё не взятые шаги   */

void time_if_init(void)
{
  time_sim_reset();
}

uint32_t time_if_now_ms(void)
{
  return s_now_ms;
}

bool time_if_take_tick(void)
{
  if (s_pending_steps == 0U)
  {
    return false;
  }

  s_pending_steps--;
  return true;
}

void time_sim_reset(void)
{
  s_now_ms = 0U;
  s_acc_ms = 0U;
  s_pending_steps = 0U;
}

void time_sim_advance_ms(uint32_t ms)
{
  s_now_ms += ms;
  s_acc_ms += ms;

  while (s_acc_ms >= TIME_IF_STEP_MS)
  {
    s_acc_ms -= TIME_IF_STEP_MS;
    s_pending_steps++;
  }
}
