/**
  ******************************************************************************
  * @file    test_pid_oracle.c
  * @brief   Оракул ПИД: наша реализация против TDisPID модели (S6, L2).
  ******************************************************************************
  * Задача теста - дать ЧИСЛОВОЙ ответ на вопрос «правильный ли у нас D-член»
  * а не подтвердить уже принятое решение.
  *
  * Обе реализации считаются на одном и том же сигнале ошибки из профиля:
  *   наша     - algo/pid.c;
  *   оракул   - TDisPID (discrete.pas):     X = X·(1 − tau/tdif) − e·kd·tau/tdif²,
  *                                          D = X + e·kd/tdif.
  * Разница в выходе u и есть вклад D-члена.
  *
  * История решения (S6):
  *   до правки D = (kd/tdif)·Δe дал расхождение 0,1047° в установившемся
  *   режиме - больше согласованного 0,1°, поэтому D заменён на фильтр;
  *   сейчас расхождение 0,0000°, и тест сторожит, чтобы будущие изменения
  *   ПИД не разошлись с моделью снова.
  *
  * Правило решения (согласовано с владельцем проекта):
  *   установившийся режим <= 0,1°, фронт <= 1,0°  -> оставляем как есть;
  *   больше                                        -> меняем D на фильтр.
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "chain.h"
#include "params.h"
#include "sensor_params.h"

#define MAX_LINE_LEN        200U

#define ORACLE_STEADY_LIMIT_DEG   0.1f
#define ORACLE_FRONT_LIMIT_DEG    1.0f

/* Вторая реализация регулятора: D-составляющая с фильтром, как в модели. */
typedef struct
{
  float x;        /* состояние фильтра дифференциатора   */
  float i_term;   /* накопленный интеграл (уже с ki)     */
} oracle_t;

static void oracle_reset(oracle_t *oracle)
{
  oracle->x = 0.0f;
  oracle->i_term = 0.0f;
}

/* Один подшаг 1 мс. Повторяет структуру algo/pid.c: P + I + D, анти-windup,
 * ограничение выхода; отличается только D-составляющей. */
static float oracle_update(oracle_t *oracle, float e)
{
  const float tau = OA_PID_DT_S;
  const float tdif = OA_PID_TDIF_S;
  const float u_min = -OA_PID_OUT_LIMIT_RAD;
  const float u_max = OA_PID_OUT_LIMIT_RAD;
  float p;
  float d;
  float i_new;
  float u;

  if (!isfinite(e))
  {
    oracle_reset(oracle);
    return 0.0f;
  }

  p = OA_PID_KP * e;

  oracle->x = (oracle->x * (1.0f - (tau / tdif)))
              - (e * OA_PID_KD * tau / (tdif * tdif));
  d = oracle->x + (e * OA_PID_KD / tdif);

  i_new = oracle->i_term + (OA_PID_KI * tau * e);
  u = p + i_new + d;

  if ((u > u_max) && (e > 0.0f))
  {
    i_new = oracle->i_term;
    u = u_max;
  }
  else if ((u < u_min) && (e < 0.0f))
  {
    i_new = oracle->i_term;
    u = u_min;
  }

  oracle->i_term = i_new;

  if (u < u_min)
  {
    u = u_min;
  }
  else if (u > u_max)
  {
    u = u_max;
  }

  return u;
}

/* 10 подшагов по 1 мс с одной ошибкой - как pid_update_substeps у нас. */
static float oracle_step(oracle_t *oracle, float e)
{
  float u = 0.0f;
  unsigned int i;

  for (i = 0U; i < OA_PID_SUBSTEPS; i++)
  {
    u = oracle_update(oracle, e);
  }

  return u;
}

int main(int argc, char **argv)
{
  static const float k_deg_to_rad = 0.017453292519943295f;
  FILE *handle;
  char line[MAX_LINE_LEN];
  chain_state_t chain;
  oracle_t oracle;
  unsigned int rows = 0U;
  float max_diff_deg = 0.0f;
  float max_diff_steady_deg = 0.0f;
  float max_diff_front_deg = 0.0f;
  uint32_t max_diff_t_ms = 0U;
  int failures = 0;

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

  chain_init(&chain);
  oracle_reset(&oracle);

  while (fgets(line, (int)sizeof(line), handle) != NULL)
  {
    unsigned int t_ms;
    float steer_deg;
    float yaw_deg_s;
    float speed_kmh;
    chain_input_t in;
    float u_ours_deg;
    float u_oracle_deg;
    float diff_deg;

    if ((line[0] == '#') || (strncmp(line, "t_ms", 4U) == 0))
    {
      continue;
    }

    if (sscanf(line, "%u,%f,%f,%f", &t_ms, &steer_deg, &yaw_deg_s,
               &speed_kmh) != 4)
    {
      continue;
    }

    in.t_ms = t_ms;
    in.delta_wheel_rad = steer_deg * k_deg_to_rad;
    in.yaw_rate_meas_rad_s = yaw_deg_s * k_deg_to_rad;
    in.speed_mps = speed_kmh / 3.6f;
    in.delta_valid = true;
    in.speed_valid = true;
    in.yaw_valid = true;

    chain_step(&chain, &in);

    if (!chain.out.recommendation_valid)
    {
      /* Вне сопровождения ПИД не работает: сравнивать нечего, но состояние
       * оракула должно совпадать с нашим (оба сброшены). */
      oracle_reset(&oracle);
      rows++;
      continue;
    }

    u_oracle_deg = oracle_step(&oracle, chain.out.err_rad_s) * OA_RAD_TO_DEG;
    u_ours_deg = chain.out.u_rad * OA_RAD_TO_DEG;
    diff_deg = fabsf(u_oracle_deg - u_ours_deg);

    if (diff_deg > max_diff_deg)
    {
      max_diff_deg = diff_deg;
      max_diff_t_ms = t_ms;
    }

    /* Установившийся режим: 9-26 с, ошибка почти постоянна. */
    if ((t_ms >= 9000U) && (t_ms <= 26000U) && (diff_deg > max_diff_steady_deg))
    {
      max_diff_steady_deg = diff_deg;
    }

    /* Фронты: вход 5-9 с и возврат 25-28 с - там ошибка меняется быстро. */
    if (((t_ms >= 5000U) && (t_ms <= 9000U))
        || ((t_ms >= 25000U) && (t_ms <= 28000U)))
    {
      if (diff_deg > max_diff_front_deg)
      {
        max_diff_front_deg = diff_deg;
      }
    }

    rows++;
  }

  fclose(handle);

  printf("pid_oracle: строк %u\n", rows);
  printf("  max |u(наш) - u(TDisPID)| = %.4f° (момент %lu мс)\n",
         (double)max_diff_deg, (unsigned long)max_diff_t_ms);
  printf("  установившийся режим (9-26 с): %.4f° (допуск %.2f°)\n",
         (double)max_diff_steady_deg, (double)ORACLE_STEADY_LIMIT_DEG);
  printf("  фронты (5-9 с, 25-28 с): %.4f° (допуск %.1f°)\n",
         (double)max_diff_front_deg, (double)ORACLE_FRONT_LIMIT_DEG);

  if (rows != 3001U)
  {
    printf("FAIL: ожидалось 3001 строка, получено %u\n", rows);
    failures++;
  }

  if (max_diff_steady_deg > ORACLE_STEADY_LIMIT_DEG)
  {
    printf("FAIL: в установившемся режиме %.4f° > %.2f°\n",
           (double)max_diff_steady_deg, (double)ORACLE_STEADY_LIMIT_DEG);
    failures++;
  }

  if (max_diff_front_deg > ORACLE_FRONT_LIMIT_DEG)
  {
    printf("FAIL: на фронте %.4f° > %.1f°\n",
           (double)max_diff_front_deg, (double)ORACLE_FRONT_LIMIT_DEG);
    failures++;
  }

  if (failures == 0)
  {
    printf("pid_oracle: D-член можно оставить без фильтра "
           "(в пределах согласованных допусков)\n");
    return 0;
  }

  printf("pid_oracle: расхождение выше допуска - требуется D с фильтром "
         "(TDisPID, ~10 строк в algo/pid.c)\n");
  return 1;
}
