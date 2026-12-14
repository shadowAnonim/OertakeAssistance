/**
  ******************************************************************************
  * @file    test_simintech_profile.c
  * @brief   Прогон сценария SimInTech через автомат (этап S10, L2).
  ******************************************************************************
  * Профиль simintech-scenario/data/scenario_simintech.csv построен из реальных сигналов
  * модели (tools/collect_simintech_signals.py, tools/gen_scenario_simintech.py):
  * угол руля после ФНЧ 0,3 с, r_изм (SMI700), v_meas (DF11).
  *
  * Проверяется:
  *   1) последовательность состояний автомата на сценарии модели (10 переходов);
  *   2) в установившихся режимах наша стационарная r_эт совпадает с r_эт
  *      модели Macro_8 (колонка model_r_ref_deg_s профиля) в пределах 0,05 °/с.
  *
  * Расхождения на фронтах (динамика Macro_8) не проверяются - это предмет
  * решения S10 (добавлять ли динамику/фильтры).
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "app_automaton.h"
#include "params.h"
#include "sensor_params.h"

#define MAX_LINE_LEN       300U
#define MAX_TRANSITIONS     32U
#define TIME_TOLERANCE_MS   20U
#define STEADY_TOL_DEG_S     0.05f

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

static transition_t g_tr[MAX_TRANSITIONS];
static unsigned int g_tr_count;

static void record(uint32_t t_ms, app_state_t state)
{
  if (g_tr_count < MAX_TRANSITIONS)
  {
    g_tr[g_tr_count].t_ms = t_ms;
    g_tr[g_tr_count].state = state;
  }
  g_tr_count++;
}

int main(int argc, char **argv)
{
  static const struct
  {
    uint32_t t_ms;
    app_state_t state;
  } expected[] = {
    {     0U, APP_STATE_MONITORING },
    {  5080U, APP_STATE_TRACKING   },
    {  6660U, APP_STATE_SETTLING   },
    {  6780U, APP_STATE_TRACKING   },
    {  8530U, APP_STATE_SETTLING   },
    { 10530U, APP_STATE_MONITORING },
    { 22080U, APP_STATE_TRACKING   },
    { 23660U, APP_STATE_SETTLING   },
    { 23780U, APP_STATE_TRACKING   },
    { 25530U, APP_STATE_SETTLING   },
    { 27530U, APP_STATE_MONITORING }
  };

  static const struct
  {
    uint32_t lo_ms;
    uint32_t hi_ms;
  } steady[] = {
    {  6000U,  6500U },
    {  7500U,  8000U },
    { 23000U, 23500U },
    { 24500U, 25000U }
  };

  FILE *handle;
  char line[MAX_LINE_LEN];
  app_automaton_t automaton;
  unsigned int rows = 0U;
  unsigned int bad_rows = 0U;
  unsigned int danger = 0U;
  unsigned int warn = 0U;
  float max_rref_steady = 0.0f;
  float max_e_steady = 0.0f;
  app_state_t prev = APP_STATE_INIT;
  unsigned int i;

  if (argc < 2)
  {
    printf("FAIL: не передан путь к scenario_simintech.csv\n");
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
    float steer_deg, yaw_deg_s, speed_kmh;
    float src_deg, src_kmh;
    float model_rref_deg_s, model_e_deg_s, model_u_deg;
    chain_input_t in;

    if ((line[0] == '#') || (strncmp(line, "t_ms", 4U) == 0))
    {
      continue;
    }

    if (sscanf(line, "%u,%f,%f,%f,%f,%f,%f,%f,%f",
               &t_ms, &steer_deg, &yaw_deg_s, &speed_kmh,
               &src_deg, &src_kmh,
               &model_rref_deg_s, &model_e_deg_s, &model_u_deg) != 9)
    {
      bad_rows++;
      continue;
    }

    (void)src_deg;
    (void)src_kmh;
    (void)model_u_deg;

    in.t_ms = t_ms;
    in.delta_wheel_rad = steer_deg / OA_RAD_TO_DEG;
    in.yaw_rate_meas_rad_s = yaw_deg_s / OA_RAD_TO_DEG;
    in.speed_mps = speed_kmh / 3.6f;
    in.delta_valid = true;
    in.speed_valid = true;
    in.yaw_valid = true;

    app_automaton_step(&automaton, &in);

    if (automaton.state != prev)
    {
      record(t_ms, automaton.state);
      prev = automaton.state;
    }

    if (automaton.chain.out.level == OA_LEVEL_DANGER)
    {
      danger++;
    }
    else if (automaton.chain.out.level == OA_LEVEL_WARN)
    {
      warn++;
    }

    /* Установившиеся участки: наша r_эт против r_эт модели Macro_8. */
    for (i = 0U; i < (unsigned int)(sizeof(steady) / sizeof(steady[0])); i++)
    {
      if ((t_ms >= steady[i].lo_ms) && (t_ms <= steady[i].hi_ms))
      {
        float r_ref_deg = automaton.chain.out.yaw_rate_ref_rad_s * OA_RAD_TO_DEG;
        float e_deg = automaton.chain.out.err_rad_s * OA_RAD_TO_DEG;
        float dr = fabsf(r_ref_deg - model_rref_deg_s);
        float de = fabsf(e_deg - model_e_deg_s);

        if (dr > max_rref_steady)
        {
          max_rref_steady = dr;
        }
        if (de > max_e_steady)
        {
          max_e_steady = de;
        }
      }
    }

    rows++;
  }

  fclose(handle);

  printf("simintech_profile: строк %u, битых %u, переходов %u\n",
         rows, bad_rows, g_tr_count);
  printf("  уровни: DANGER %u шагов, WARN %u шагов\n", danger, warn);
  printf("  установившиеся участки: max|Δr_эт| = %.4f °/с, max|Δe| = %.4f °/с "
         "(допуск %.2f)\n",
         (double)max_rref_steady, (double)max_e_steady,
         (double)STEADY_TOL_DEG_S);

  check(rows == 3001U, "в профиле 3001 строка");
  check(bad_rows == 0U, "битых строк нет");

  check(g_tr_count == (unsigned int)(sizeof(expected) / sizeof(expected[0])),
        "число переходов состояний совпадает с ожидаемым");

  for (i = 0U; i < g_tr_count
               && i < (unsigned int)(sizeof(expected) / sizeof(expected[0])); i++)
  {
    uint32_t dt = (g_tr[i].t_ms >= expected[i].t_ms)
                      ? (g_tr[i].t_ms - expected[i].t_ms)
                      : (expected[i].t_ms - g_tr[i].t_ms);

    if ((g_tr[i].state != expected[i].state) || (dt > TIME_TOLERANCE_MS))
    {
      printf("FAIL: переход %u: получено (%lu мс, %s), ожидалось (%lu мс, %s)\n",
             i,
             (unsigned long)g_tr[i].t_ms, app_state_name(g_tr[i].state),
             (unsigned long)expected[i].t_ms, app_state_name(expected[i].state));
      g_failures++;
    }
  }

  check(max_rref_steady <= STEADY_TOL_DEG_S,
        "r_эт в установившихся режимах совпадает с моделью (<= 0,05 °/с)");
  check(max_e_steady <= STEADY_TOL_DEG_S,
        "e в установившихся режимах совпадает с моделью (<= 0,05 °/с)");

  if (g_failures != 0)
  {
    printf("провалов: %d\n", g_failures);
    return 1;
  }

  printf("simintech_profile: все проверки пройдены\n");
  return 0;
}
