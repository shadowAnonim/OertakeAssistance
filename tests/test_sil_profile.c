/**
  ******************************************************************************
  * @file    test_sil_profile.c
  * @brief   SIL-прогон профиля 30 с через конвейер и автомат (S6, L2).
  ******************************************************************************
  * Строки tests/data/scenario_30s.csv подаются по одной на шаг 10 мс - ровно
  * так же, как это делает прошивка в сборке OA_DATA_SOURCE=csv.
  *
  * Проверяется последовательность, заданная ТЗ §4.2:
  *   0 - 7,2 с   мониторинг (руль почти прямой);
  *   7,2 с       вход в сопровождение (|δ| >= 0,037 рад);
  *   7,2 - 26,2  сопровождение, уровни не выше "Внимание";
  *   26,2 с      возврат в мониторинг (|δ| <= 0,030 рад);
  *   26,2 - 28,2 контроль затухания (SETTLING, 2 с);
  *   28,2 - 30 с мониторинг.
  *
  * Допуски: вход/выход - 0,2 с (квантование угла 0,1° и плавный фронт),
  * длительность затухания - один такт.
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "app_automaton.h"
#include "params.h"

#define MAX_LINE_LEN        200U
#define MAX_TRANSITIONS      16U

#define ENTER_MIN_MS       7000U
#define ENTER_MAX_MS       7400U
#define EXIT_MIN_MS       26000U
#define EXIT_MAX_MS       26400U

static int g_failures;

static void check(bool condition, const char *what)
{
  if (!condition)
  {
    printf("FAIL: %s\n", what);
    g_failures++;
  }
}

typedef struct
{
  uint32_t    t_ms;
  app_state_t state;
} transition_t;

static transition_t g_transitions[MAX_TRANSITIONS];
static unsigned int g_transition_count;

static void record_transition(uint32_t t_ms, app_state_t state)
{
  if (g_transition_count < MAX_TRANSITIONS)
  {
    g_transitions[g_transition_count].t_ms = t_ms;
    g_transitions[g_transition_count].state = state;
  }

  g_transition_count++;
}

/* Время первого перехода в указанное состояние (0, если перехода нет). */
static uint32_t transition_time(app_state_t state)
{
  unsigned int i;

  for (i = 0U; i < g_transition_count && i < MAX_TRANSITIONS; i++)
  {
    if (g_transitions[i].state == state)
    {
      return g_transitions[i].t_ms;
    }
  }

  return 0U;
}

/* Время первого перехода в указанное состояние после момента after_ms. */
static uint32_t transition_time_after(app_state_t state, uint32_t after_ms)
{
  unsigned int i;

  for (i = 0U; i < g_transition_count && i < MAX_TRANSITIONS; i++)
  {
    if ((g_transitions[i].state == state)
        && (g_transitions[i].t_ms >= after_ms))
    {
      return g_transitions[i].t_ms;
    }
  }

  return 0U;
}

int main(int argc, char **argv)

{
  static const float k_deg_to_rad = 0.017453292519943295f;
  FILE *handle;
  char line[MAX_LINE_LEN];
  app_automaton_t automaton;
  unsigned int rows = 0U;
  unsigned int bad_rows = 0U;
  unsigned int tracking_steps = 0U;
  unsigned int warn_steps = 0U;
  unsigned int danger_steps = 0U;
  unsigned int no_recommendation = 0U;
  float max_err = 0.0f;
  float max_u = 0.0f;
  uint32_t track_enter_ms;
  uint32_t track_exit_ms;
  uint32_t settle_exit_ms;

  if (argc < 2)
  {
    printf("FAIL: не передан путь к scenario_30s.csv\n");
    return 1;
  }

  handle = fopen(argv[1], "r");
  if (handle == NULL)
  {
    printf("FAIL: не открыт файл %s\n", argv[1]);
    return 1;
  }

  app_automaton_init(&automaton);

  while (fgets(line, (int)sizeof(line), handle) != NULL)
  {
    unsigned int t_ms;
    float steer_deg;
    float yaw_deg_s;
    float speed_kmh;
    chain_input_t in;
    app_state_t before;

    if ((line[0] == '#') || (strncmp(line, "t_ms", 4U) == 0))
    {
      continue;
    }

    if (sscanf(line, "%u,%f,%f,%f", &t_ms, &steer_deg, &yaw_deg_s,
               &speed_kmh) != 4)
    {
      bad_rows++;
      continue;
    }

    in.t_ms = t_ms;
    in.delta_wheel_rad = steer_deg * k_deg_to_rad;
    in.yaw_rate_meas_rad_s = yaw_deg_s * k_deg_to_rad;
    in.speed_mps = speed_kmh / 3.6f;
    in.delta_valid = true;
    in.speed_valid = true;
    in.yaw_valid = true;

    before = automaton.state;
    app_automaton_step(&automaton, &in);

    if (automaton.state != before)
    {
      record_transition(t_ms, automaton.state);
    }

    if (automaton.state == APP_STATE_TRACKING)
    {
      tracking_steps++;

      if (!automaton.chain.out.recommendation_valid)
      {
        no_recommendation++;
      }

      if (fabsf(automaton.chain.out.err_rad_s) > max_err)
      {
        max_err = fabsf(automaton.chain.out.err_rad_s);
      }

      if (fabsf(automaton.chain.out.u_rad) > max_u)
      {
        max_u = fabsf(automaton.chain.out.u_rad);
      }

      if (automaton.chain.out.level == OA_LEVEL_DANGER)
      {
        danger_steps++;
      }
      else if (automaton.chain.out.level == OA_LEVEL_WARN)
      {
        warn_steps++;
      }
    }

    rows++;
  }

  fclose(handle);

  track_enter_ms = transition_time(APP_STATE_TRACKING);
  track_exit_ms = transition_time(APP_STATE_SETTLING);
  settle_exit_ms = transition_time_after(APP_STATE_MONITORING, 20000U);

  printf("sil_profile: строк %u, битых %u, переходов %u\n",
         rows, bad_rows, g_transition_count);
  printf("  TRACK с %lu мс, SETTLE с %lu мс, снова MONITOR с %lu мс\n",
         (unsigned long)track_enter_ms,
         (unsigned long)track_exit_ms,
         (unsigned long)settle_exit_ms);
  printf("  шагов в сопровождении %u, WARN %u, DANGER %u, без рекомендации %u\n",
         tracking_steps, warn_steps, danger_steps, no_recommendation);
  printf("  max|e| = %.5f рад/с (норма %.6f), max|u| = %.4f рад\n",
         (double)max_err, (double)OA_ERR_NORM_RAD_S, (double)max_u);

  /* --- Профиль разобран полностью ------------------------------------------ */
  check(rows == 3001U, "в профиле 3001 строка");
  check(bad_rows == 0U, "битых строк нет");

  /* --- Последовательность состояний ---------------------------------------- */
  check(g_transition_count == 4U,
        "ровно 4 перехода: INIT->MONITOR->TRACK->SETTLE->MONITOR");
  check((track_enter_ms >= ENTER_MIN_MS) && (track_enter_ms <= ENTER_MAX_MS),
        "вход в сопровождение около 7,2 с");
  check((track_exit_ms >= EXIT_MIN_MS) && (track_exit_ms <= EXIT_MAX_MS),
        "выход в затухание около 26,2 с");
  check((settle_exit_ms >= (track_exit_ms + 2000U - 10U))
            && (settle_exit_ms <= (track_exit_ms + 2000U + 10U)),
        "затухание длится ровно 2,0 с");
  check(automaton.state == APP_STATE_MONITORING,
        "к концу профиля режим - ожидание");

  /* --- Уровни и рекомендация ----------------------------------------------- */
  check(danger_steps == 0U, "в штатном профиле нет \"Опасности\"");
  check((warn_steps * 20U) <= tracking_steps,
        "\"Внимание\" не более 5 % шагов сопровождения");
  check(no_recommendation == 0U,
        "в сопровождении рекомендация выдаётся на каждом шаге");
  check(max_err < OA_ERR_NORM_RAD_S,
        "|e| на всём профиле меньше нормы 0,008116 рад/с");
  check(max_u <= OA_PID_OUT_LIMIT_RAD, "выход ПИД в пределах ±780°");

  if (g_failures != 0)
  {
    printf("провалов: %d\n", g_failures);
    return 1;
  }

  printf("sil_profile: все проверки пройдены\n");
  return 0;
}
