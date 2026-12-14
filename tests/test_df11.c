/**
  ******************************************************************************
  * @file    test_df11.c
  * @brief   Тесты пересчёта импульсов DF11 в скорость (этап S3, уровень L1).
  ******************************************************************************
  * Формулы: f = pulses/dt, ω = 2π·f/N, v = R_w·ω.
  * N = DF11_TEETH (PROVISIONAL), R_w = WHEEL_RADIUS_M.
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "df11.h"
#include "sensor_params.h"

static int g_failures;

static void check(bool condition, const char *what)
{
  if (!condition)
  {
    printf("FAIL: %s\n", what);
    g_failures++;
  }
}

static bool near(float a, float b, float eps)
{
  return fabsf(a - b) <= eps;
}

int main(void)
{
  const float two_pi = 2.0f * OA_PI;
  float freq;
  float omega;

  /* 1. 1000 импульсов за 1000 мс = 1000 Гц. */
  check(near(df11_pulses_to_freq(1000u, 1000u), 1000.0f, 1e-4f),
        "1000 импульсов/с = 1000 Гц");

  /* 2. 500 импульсов за 1000 мс = 500 Гц. */
  check(near(df11_pulses_to_freq(500u, 1000u), 500.0f, 1e-4f),
        "500 импульсов/с = 500 Гц");

  /* 3. Нулевой интервал и нулевые импульсы. */
  check(df11_pulses_to_freq(100u, 0u) == 0.0f, "dt = 0 не делит на ноль");
  check(df11_pulses_to_freq(0u, 1000u) == 0.0f, "нет импульсов - нет частоты");

  /* 4. Нулевая частота - нулевая скорость. */
  check(df11_freq_to_omega(0.0f) == 0.0f, "0 Гц - 0 рад/с");
  check(df11_freq_to_speed(0.0f) == 0.0f, "0 Гц - 0 м/с");

  /* 5. 1000 Гц при 48 зубьях: ω = 2π·1000/48 ≈ 130,90 рад/с. */
  omega = df11_freq_to_omega(1000.0f);
  check(near(omega, two_pi * 1000.0f / 48.0f, 1e-3f), "ω = 2π·f/N");

  /* 6. Линейная скорость: v = R_w·ω ≈ 39,27 м/с (141,4 км/ч). */
  check(near(df11_freq_to_speed(1000.0f), 0.3f * omega, 1e-3f),
        "v = R_w·ω");

  /* 7. Число зубьев - параметр: вдвое меньше зубьев - вдвое больше ω. */
  check(near(df11_freq_to_omega_n(1000.0f, 24u), 2.0f * omega, 1e-3f),
        "24 зуба дают удвоенную ω");

  /* 8. Нулевое число зубьев защищено. */
  check(df11_freq_to_omega_n(1000.0f, 0u) == 0.0f, "N = 0 не делит на ноль");

  /* 9. Обратная проверка: 20 м/с при 48 зубьях - это ≈ 509,3 Гц. */
  freq = (20.0f / WHEEL_RADIUS_M) * 48.0f / two_pi;
  check(near(freq, 509.296f, 0.01f), "20 м/с соответствует 509,3 Гц");
  check(near(df11_freq_to_speed(freq), 20.0f, 1e-3f), "обратный пересчёт в м/с");

  /* 10. Проверка правдоподобия частоты. */
  check(df11_check_freq(0.0f) == DF11_OK, "0 Гц допустима");
  check(df11_check_freq(DF11_MAX_FREQ_HZ) == DF11_OK, "максимум допустим");
  check(df11_check_freq(DF11_MAX_FREQ_HZ + 1.0f) == DF11_ERR_FREQ,
        "выше максимума - ошибка");
  check(df11_check_freq(-1.0f) == DF11_ERR_FREQ, "отрицательная частота - ошибка");
  check(df11_check_freq(nanf("")) == DF11_ERR_FREQ, "NaN - ошибка");

  /* 11. Импульсы сразу в скорость. */
  check(near(df11_pulses_to_speed(1000u, 1000u), df11_freq_to_speed(1000.0f),
             1e-4f),
        "импульсы -> скорость одним вызовом");

  if (g_failures == 0)
  {
    printf("df11: все проверки пройдены\n");
    return 0;
  }

  printf("df11: провалено проверок: %d\n", g_failures);
  return 1;
}
