/**
  ******************************************************************************
  * @file    test_profile_model.c
  * @brief   Согласованность r_эт с профилем сценария (этап S5, уровень L1/L2).
  ******************************************************************************
  * Берём steer_deg из tests/data/scenario_30s.csv, считаем r_эт нашей моделью
  * и сравниваем с колонкой yaw_rate_deg_s.
  *
  * Допуск 0,03 °/с объясняется данными, а не реализацией:
  *   - квантование угла до 0,1° даёт до 0,05° -> ~0,018 °/с;
  *   - синтетическое "дрожание" профиля 0,01 °/с.
  * Вместе <= 0,028 °/с, то есть 6 % от нормы 0,008116 рад/с (0,465 °/с).
  *
  * Тест фиксирует согласованность БЕЗ фильтров 0,3 с. Если фильтры будут
  * включены, допуск придётся пересмотреть (лаг 0,3 с даст ~0,14 °/с на
  * фронтах) - это осознанное изменение, а не регресс.
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "model.h"
#include "params.h"

#define MAX_LINE_LEN        200
#define MAX_DEVIATION_DEG_S 0.03f

static const float k_deg_to_rad = 0.017453292519943295f;
static const float k_rad_to_deg = 57.29577951308232f;

int main(int argc, char **argv)
{
  FILE *handle;
  char line[MAX_LINE_LEN];
  unsigned int rows = 0U;
  unsigned int bad_rows = 0U;
  float max_dev = 0.0f;
  float max_dev_steady = 0.0f;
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

  while (fgets(line, (int)sizeof(line), handle) != NULL)
  {
    unsigned int t_ms;
    float steer_deg;
    float yaw_deg_s;
    float speed_kmh;
    float v_mps;
    float delta_rad;
    float r_ref;
    float r_model;
    float dev;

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

    v_mps = speed_kmh / 3.6f;
    delta_rad = steer_deg * k_deg_to_rad;
    r_model = model_yaw_rate_ref(v_mps, delta_rad);
    r_ref = yaw_deg_s * k_deg_to_rad;
    dev = fabsf(r_model - r_ref) * k_rad_to_deg;

    if (dev > max_dev)
    {
      max_dev = dev;
    }

    /* Установившиеся участки: 8-13 с (расчёт) и 13-26 с (движение). */
    if ((t_ms >= 8000U) && (t_ms <= 26000U) && (dev > max_dev_steady))
    {
      max_dev_steady = dev;
    }

    rows++;
  }

  fclose(handle);

  printf("profile_model: строк %u, битых %u, max %.4f °/с, "
         "установившийся max %.4f °/с (допуск %.2f)\n",
         rows, bad_rows, (double)max_dev, (double)max_dev_steady,
         (double)MAX_DEVIATION_DEG_S);

  if (rows != 3001U)
  {
    printf("FAIL: ожидалось 3001 строка, получено %u\n", rows);
    failures++;
  }

  if (bad_rows != 0U)
  {
    printf("FAIL: битых строк %u\n", bad_rows);
    failures++;
  }

  if (max_dev > MAX_DEVIATION_DEG_S)
  {
    printf("FAIL: расхождение с профилем %.4f °/с > %.2f °/с\n",
           (double)max_dev, (double)MAX_DEVIATION_DEG_S);
    failures++;
  }

  if (max_dev_steady > MAX_DEVIATION_DEG_S)
  {
    printf("FAIL: на установившихся участках %.4f °/с > %.2f °/с\n",
           (double)max_dev_steady, (double)MAX_DEVIATION_DEG_S);
    failures++;
  }

  if (failures == 0)
  {
    printf("profile_model: все проверки пройдены\n");
    return 0;
  }

  return 1;
}
