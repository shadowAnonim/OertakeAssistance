/**
  ******************************************************************************
  * @file    test_scenario_csv.c
  * @brief   Проверка синтетического профиля tests/data/scenario_30s.csv (S3).
  ******************************************************************************
  * Файл сгенерирован tools/gen_scenario_csv.py и помечен SYNTHETIC.
  * Проверяется: формат, шаг 10 мс, длительность 30 с, прохождение порогов ТЗ
  * (0,037 рад на перестроении, 0,030 рад на возврате), правдоподобность
  * рыскания и скорости.
  *
  * Запуск: test_scenario_csv <путь к csv>  (путь задаёт tests/CMakeLists.txt).
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/* 30 с по 10 мс включительно: 0, 10, ..., 30000. */
#define EXPECTED_ROWS 3001
#define STEP_MS       10u

/* Пороги ТЗ в градусах: 0,037 рад = 2,12°, 0,030 рад = 1,72°; данные
 * квантованы до 0,1°, поэтому сравниваем с ближайшими «сырыми» значениями. */
#define STEER_UP_DEG    2.2f
#define STEER_DOWN_DEG  1.7f

static int g_failures;

static void check(bool condition, const char *what)
{
  if (!condition)
  {
    printf("FAIL: %s\n", what);
    g_failures++;
  }
}

int main(int argc, char **argv)
{
  FILE *file;
  char line[256];
  int rows = 0;
  bool header_seen = false;
  bool zero_before_5s = true;
  bool zero_after_28s = true;
  bool above = false;
  float steer_max = 0.0f;
  float t_up = -1.0f;
  float t_down = -1.0f;
  float yaw_min = 1.0e9f;
  float yaw_max = -1.0e9f;
  float speed_min = 1.0e9f;
  float speed_max = -1.0e9f;

  if (argc < 2)
  {
    printf("FAIL: не передан путь к CSV\n");
    return 1;
  }

  file = fopen(argv[1], "r");
  if (file == NULL)
  {
    printf("FAIL: не удалось открыть %s\n", argv[1]);
    return 1;
  }

  while (fgets(line, (int)sizeof(line), file) != NULL)
  {
    unsigned t_ms;
    float steer_deg;
    float yaw_deg_s;
    float speed_kmh;

    if (line[0] == '#')
    {
      continue;
    }

    if (!header_seen)
    {
      check(strncmp(line, "t_ms,steer_deg,yaw_rate_deg_s,speed_kmh", 38u) == 0,
            "шапка колонок совпадает");
      header_seen = true;
      continue;
    }

    if (sscanf(line, "%u,%f,%f,%f", &t_ms, &steer_deg, &yaw_deg_s,
               &speed_kmh) != 4)
    {
      check(false, "строка профиля разобрана");
      continue;
    }

    rows++;

    if ((int)t_ms != (rows - 1) * (int)STEP_MS)
    {
      check(false, "время монотонно с шагом 10 мс");
    }

    if (fabsf(steer_deg) > steer_max)
    {
      steer_max = fabsf(steer_deg);
    }
    if ((t_ms < 5000u) && (fabsf(steer_deg) > 0.001f))
    {
      zero_before_5s = false;
    }
    if ((t_ms > 28000u) && (fabsf(steer_deg) > 0.001f))
    {
      zero_after_28s = false;
    }

    /* Первое прохождение порога вверх - перестроение. */
    if (!above && (fabsf(steer_deg) >= STEER_UP_DEG))
    {
      above = true;
      t_up = (float)t_ms / 1000.0f;
    }
    /* Первое падение ниже порога после манёвра - возврат. */
    if (above && (t_ms > 13000u) && (fabsf(steer_deg) <= STEER_DOWN_DEG) &&
        (t_down < 0.0f))
    {
      t_down = (float)t_ms / 1000.0f;
    }

    /* Окно расчёта: 8...12 с. */
    if ((t_ms >= 8000u) && (t_ms <= 12000u))
    {
      if (yaw_deg_s < yaw_min)
      {
        yaw_min = yaw_deg_s;
      }
      if (yaw_deg_s > yaw_max)
      {
        yaw_max = yaw_deg_s;
      }
    }

    if (speed_kmh < speed_min)
    {
      speed_min = speed_kmh;
    }
    if (speed_kmh > speed_max)
    {
      speed_max = speed_kmh;
    }
  }

  fclose(file);

  check(header_seen, "в файле есть шапка колонок");
  check(rows == EXPECTED_ROWS, "ровно 3001 строка (30 с по 10 мс)");
  check(zero_before_5s, "0...5 с: руль в нуле");
  check(zero_after_28s, "после 28 с: руль вернулся в ноль");
  check((steer_max >= 2.5f) && (steer_max <= 2.7f),
        "пик угла ≈ 0,045 рад (2,6°)");
  check((t_up >= 6.5f) && (t_up <= 8.0f),
        "порог 0,037 рад пройден на перестроении (6,5...8 с)");
  check((t_down >= 26.0f) && (t_down <= 27.6f),
        "порог 0,030 рад пройден на возврате (26...27,6 с)");
  check((yaw_min > 0.6f) && (yaw_max < 1.2f),
        "рыскание в окне расчёта 0,6...1,2 °/с");
  check((speed_min > 71.0f) && (speed_max < 73.0f), "скорость 72 км/ч");

  if (g_failures == 0)
  {
    printf("scenario_csv: все проверки пройдены (порог вверх %.2f с, вниз %.2f с)\n",
           (double)t_up, (double)t_down);
    return 0;
  }

  printf("scenario_csv: провалено проверок: %d\n", g_failures);
  return 1;
}
