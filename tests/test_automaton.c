/**
  ******************************************************************************
  * @file    test_automaton.c
  * @brief   Автомат сценария (этап S6, уровень L1).
  ******************************************************************************
  * Проверяются переходы и длительности этапа S6:
  *   INIT -> MONITORING -> TRACKING -> SETTLING -> MONITORING,
  *   затухание ровно 2 с (200 шагов), возобновление манёвра,
  *   FAULT после 0,5 с без данных (50 шагов) и выход из него.
  ******************************************************************************
  */

#include <stdbool.h>
#include <stdio.h>

#include "app_automaton.h"

static int g_failures;

static void check(bool condition, const char *what)
{
  if (!condition)
  {
    printf("FAIL: %s\n", what);
    g_failures++;
  }
}

static chain_input_t make_input(uint32_t t_ms, float delta_rad, bool valid)
{
  chain_input_t in;

  in.t_ms = t_ms;
  in.delta_wheel_rad = valid ? delta_rad : 0.0f;
  in.speed_mps = valid ? 20.0f : 0.0f;
  in.yaw_rate_meas_rad_s = valid ? 0.0f : 0.0f;
  in.delta_valid = valid;
  in.speed_valid = valid;
  in.yaw_valid = valid;

  return in;
}

/* Прокрутить n шагов с одним и тем же входом. */
static void run_steps(app_automaton_t *automaton, uint32_t *t_ms,
                      float delta_rad, bool valid, uint32_t n)
{
  uint32_t i;

  for (i = 0U; i < n; i++)
  {
    chain_input_t in = make_input(*t_ms, delta_rad, valid);

    app_automaton_step(automaton, &in);
    *t_ms += 10U;
  }
}

int main(void)
{
  app_automaton_t automaton;
  uint32_t t_ms = 0U;

  /* --- INIT -> MONITORING --------------------------------------------------- */
  app_automaton_init(&automaton);
  check(automaton.state == APP_STATE_INIT, "после init состояние INIT");

  run_steps(&automaton, &t_ms, 0.0f, true, 1U);
  check(automaton.state == APP_STATE_MONITORING, "через такт - ожидание");
  check(automaton.state_steps == 0U, "счётчик шагов состояния сброшен");

  /* --- MONITORING -> TRACKING ---------------------------------------------- */
  run_steps(&automaton, &t_ms, 0.05f, true, 1U);
  check(automaton.state == APP_STATE_TRACKING, "δ = 0,05 рад - сопровождение");
  check(automaton.chain.out.recommendation_valid,
        "в сопровождении рекомендация есть");

  /* Между порогами режим не меняется - автомат остаётся в сопровождении. */
  run_steps(&automaton, &t_ms, 0.032f, true, 10U);
  check(automaton.state == APP_STATE_TRACKING,
        "δ = 0,032 рад - ещё сопровождение");

  /* --- TRACKING -> SETTLING (2 с) ------------------------------------------ */
  run_steps(&automaton, &t_ms, 0.020f, true, 1U);
  check(automaton.state == APP_STATE_SETTLING, "δ = 0,020 рад - затухание");
  check(!automaton.chain.out.recommendation_valid,
        "в затухании рекомендации нет");
  check(automaton.chain.out.level == OA_LEVEL_NONE,
        "в затухании уровня нет");

  run_steps(&automaton, &t_ms, 0.020f, true, APP_SETTLING_STEPS - 1U);
  check(automaton.state == APP_STATE_SETTLING,
        "через 1,99 с затухание ещё идёт");

  run_steps(&automaton, &t_ms, 0.020f, true, 1U);
  check(automaton.state == APP_STATE_MONITORING,
        "ровно через 2,00 с - ожидание");

  /* --- Возобновление манёвра во время затухания ---------------------------- */
  run_steps(&automaton, &t_ms, 0.05f, true, 1U);
  check(automaton.state == APP_STATE_TRACKING, "манёвр снова начался");

  run_steps(&automaton, &t_ms, 0.020f, true, 1U);
  check(automaton.state == APP_STATE_SETTLING, "затухание началось снова");

  run_steps(&automaton, &t_ms, 0.05f, true, 20U);
  check(automaton.state == APP_STATE_TRACKING,
        "возобновление манёвра отменяет затухание");

  /* --- FAULT после 0,5 с без данных ---------------------------------------- */
  app_automaton_init(&automaton);
  t_ms = 0U;

  run_steps(&automaton, &t_ms, 0.0f, true, 1U);
  check(automaton.state == APP_STATE_MONITORING, "начало: ожидание");

  run_steps(&automaton, &t_ms, 0.0f, false, APP_FAULT_HOLD_STEPS - 1U);
  check(automaton.state == APP_STATE_MONITORING,
        "0,49 с без данных - ещё не отказ");

  run_steps(&automaton, &t_ms, 0.0f, false, 1U);
  check(automaton.state == APP_STATE_FAULT, "0,50 с без данных - FAULT");
  check(!automaton.chain.out.recommendation_valid,
        "в FAULT рекомендации нет");
  check(automaton.chain.out.level == OA_LEVEL_NONE, "в FAULT уровня нет");
  check(automaton.chain.out.u_rad == 0.0f, "в FAULT ПИД не работает");

  /* Данные вернулись при почти прямом руле - сразу в ожидание. */
  run_steps(&automaton, &t_ms, 0.0f, true, 1U);
  check(automaton.state == APP_STATE_MONITORING,
        "из FAULT в ожидание по возвращении данных");
  check(automaton.bad_steps == 0U, "счётчик плохих шагов обнулён");

  /* Данные вернулись при активном манёвре - сразу в сопровождение. */
  app_automaton_init(&automaton);
  t_ms = 0U;

  run_steps(&automaton, &t_ms, 0.0f, true, 1U);
  run_steps(&automaton, &t_ms, 0.0f, false, APP_FAULT_HOLD_STEPS);
  check(automaton.state == APP_STATE_FAULT, "отказ при ожидании");

  run_steps(&automaton, &t_ms, 0.05f, true, 1U);
  check(automaton.state == APP_STATE_TRACKING,
        "из FAULT в сопровождение при активном манёвре");

  /* --- Имена состояний ------------------------------------------------------ */
  check(app_state_name(APP_STATE_INIT)[0] == 'I', "имя INIT");
  check(app_state_name(APP_STATE_MONITORING)[0] == 'M', "имя MONITOR");
  check(app_state_name(APP_STATE_TRACKING)[0] == 'T', "имя TRACK");
  check(app_state_name(APP_STATE_SETTLING)[0] == 'S', "имя SETTLE");
  check(app_state_name(APP_STATE_FAULT)[0] == 'F', "имя FAULT");

  if (g_failures != 0)
  {
    printf("провалов: %d\n", g_failures);
    return 1;
  }

  printf("automaton: все проверки пройдены (переходов %lu)\n",
         (unsigned long)automaton.transitions);
  return 0;
}
