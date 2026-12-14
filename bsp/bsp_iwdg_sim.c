/**
  ******************************************************************************
  * @file    bsp_iwdg_sim.c
  * @brief   Подменный сторожевой таймер для хостовых тестов (этап S2).
  ******************************************************************************
  */

#include "bsp_iwdg.h"

#include "bsp_sim_hooks.h"

static bool     s_started;
static uint32_t s_kicks;

void bsp_iwdg_start(void)
{
  s_started = true;
}

void bsp_iwdg_kick(void)
{
  if (s_started)
  {
    s_kicks++;
  }
}

bool bsp_iwdg_started(void)
{
  return s_started;
}

void iwdg_sim_reset(void)
{
  s_started = false;
  s_kicks = 0U;
}

uint32_t iwdg_sim_kick_count(void)
{
  return s_kicks;
}

bool iwdg_sim_started(void)
{
  return s_started;
}
