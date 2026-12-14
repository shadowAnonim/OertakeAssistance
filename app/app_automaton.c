/**
  ******************************************************************************
  * @file    app_automaton.c
  * @brief   Автомат сценария (этап S6). См. app/app_automaton.h.
  ******************************************************************************
  */

#include <stddef.h>

#include "app_automaton.h"

/* Смена состояния: обнуляет счётчик шагов и учитывает переход. */
static void enter_state(app_automaton_t *automaton, app_state_t state)
{
  automaton->state = state;
  automaton->state_steps = 0U;
  automaton->transitions++;
}

void app_automaton_init(app_automaton_t *automaton)
{
  if (automaton == NULL)
  {
    return;
  }

  chain_init(&automaton->chain);

  automaton->state = APP_STATE_INIT;
  automaton->state_steps = 0U;
  automaton->bad_steps = 0U;
  automaton->transitions = 0U;
}

void app_automaton_step(app_automaton_t *automaton, const chain_input_t *in)
{
  bool valid;

  if ((automaton == NULL) || (in == NULL))
  {
    return;
  }

  valid = chain_input_valid(in);

  if (valid)
  {
    automaton->bad_steps = 0U;
  }
  else
  {
    automaton->bad_steps++;
  }

  automaton->state_steps++;

  /* Сначала конвейер: его режим (гистерезис по |δ|) - вход автомата. */
  chain_step(&automaton->chain, in);

  /* Данных нет дольше допустимого - FAULT: рекомендации не выдаются,
   * но автомат обязан из него выйти, как только данные вернутся. */
  if ((automaton->state != APP_STATE_FAULT)
      && (automaton->bad_steps >= APP_FAULT_HOLD_STEPS))
  {
    enter_state(automaton, APP_STATE_FAULT);
    return;
  }

  switch (automaton->state)
  {
    case APP_STATE_INIT:
      if (automaton->state_steps >= APP_INIT_STEPS)
      {
        enter_state(automaton, APP_STATE_MONITORING);
      }
      break;

    case APP_STATE_MONITORING:
      if (automaton->chain.out.mode == OA_MODE_TRACKING)
      {
        enter_state(automaton, APP_STATE_TRACKING);
      }
      break;

    case APP_STATE_TRACKING:
      if (automaton->chain.out.mode != OA_MODE_TRACKING)
      {
        enter_state(automaton, APP_STATE_SETTLING);
      }
      break;

    case APP_STATE_SETTLING:
      if (automaton->chain.out.mode == OA_MODE_TRACKING)
      {
        /* Манёвр возобновился: затухание не считаем, возвращаемся. */
        enter_state(automaton, APP_STATE_TRACKING);
      }
      else if (automaton->state_steps >= APP_SETTLING_STEPS)
      {
        enter_state(automaton, APP_STATE_MONITORING);
      }
      break;

    case APP_STATE_FAULT:
      if (valid)
      {
        /* Режим сохранён конвейером: если манёвр продолжался - вернёмся
         * сразу в сопровождение, иначе в ожидание. */
        enter_state(automaton,
                    (automaton->chain.out.mode == OA_MODE_TRACKING)
                        ? APP_STATE_TRACKING
                        : APP_STATE_MONITORING);
      }
      break;

    default:
      /* Неизвестное состояние: безопаснее отказать, чем выдать совет. */
      enter_state(automaton, APP_STATE_FAULT);
      break;
  }
}

const char *app_state_name(app_state_t state)
{
  switch (state)
  {
    case APP_STATE_MONITORING:
      return "MONITOR";

    case APP_STATE_TRACKING:
      return "TRACK";

    case APP_STATE_SETTLING:
      return "SETTLE";

    case APP_STATE_FAULT:
      return "FAULT";

    case APP_STATE_INIT:
    default:
      return "INIT";
  }
}
