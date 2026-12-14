/**
  ******************************************************************************
  * @file    test_pid.c
  * @brief   Тесты дискретного ПИД-регулятора (этап S5, уровень L1).
  ******************************************************************************
  * Проверяется: пропорциональная, интегральная и дифференциальная составляющие,
  * анти-windup, ограничение выхода, защита от NaN, подшаги 1 мс (как в модели).
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "params.h"
#include "pid.h"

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
  pid_t pid;
  float u;
  unsigned int i;

  /* 1. Настройка по умолчанию - из params.h. */
  pid_init(&pid);
  check(near(pid.kp, 25.0f, 0.0f) && near(pid.ki, 0.2f, 0.0f)
        && near(pid.kd, 0.08f, 0.0f), "коэффициенты 25 / 0,2 / 0,08");
  check(near(pid.dt, 0.001f, 0.0f) && near(pid.tdif, 0.01f, 0.0f),
        "шаг 1 мс и tdif 0,01 с");
  check(near(pid.u_max, OA_PID_OUT_LIMIT_RAD, 0.0f)
        && near(pid.u_min, -OA_PID_OUT_LIMIT_RAD, 0.0f), "выход ограничен");

  /* 2. Первый шаг: P плюс D-фильтр; X успевает измениться до расчёта D:
   *    X = −e·kd·dt/tdif² = −0,0008; D = X + e·kd/tdif = 0,0072;
   *    u = 0,025 + 0,0072 = 0,0322 (как TDisPID модели). */
  u = pid_update(&pid, 0.001f);
  check(near(u, 0.0322f, 1e-5f), "первый шаг: u = kp·e + D-фильтр = 0,0322");

  /* 3. Второй шаг: фильтр ещё не «устоялся»:
   *    X = −0,8·0,002 + 0,9·(−0,0008) = −0,00232; D = X + 8·0,002 = 0,01368;
   *    u = 0,05 + 0,01368 + 6e-7 ≈ 0,06368. */
  u = pid_update(&pid, 0.002f);
  check(near(u, 0.06368f, 1e-4f), "второй шаг: D с фильтром tdif");

  /* 4. Интеграл накапливается: 1000 шагов по e = 0,001 -> +ki·dt·Σe = 2e-4. */
  pid_reset(&pid);
  for (i = 0U; i < 1000U; i++)
  {
    u = pid_update(&pid, 0.001f);
  }
  check(near(u, 0.0252f, 1e-4f), "интеграл за 1 с: u = 0,025 + 2e-4");

  /* 5. Ограничение выхода: e = 1 рад -> p = 25 > 13,6136. */
  pid_reset(&pid);
  u = pid_update(&pid, 1.0f);
  check(near(u, OA_PID_OUT_LIMIT_RAD, 1e-3f), "выход ограничен +780°");

  /* 6. Анти-windup: 5000 шагов в насыщении, затем e = 0.
   * Интегратор обязан остаться около нуля (он замораживается, пока выход
   * упёрт в предел). Фильтр дифференциатора к этому моменту накопил X = −8
   * (установившееся значение при e = 1), поэтому при e = 0 выход даёт
   * D = 0,9·(−8) = −7,2: это штатное поведение ПИД с фильтром tdif. */
  for (i = 0U; i < 5000U; i++)
  {
    (void)pid_update(&pid, 1.0f);
  }
  u = pid_update(&pid, 0.0f);
  check(fabsf(pid.i_term) < 1e-3f, "анти-windup: интегратор не раздулся");
  check(fabsf(u) <= OA_PID_OUT_LIMIT_RAD, "выход остаётся в пределах");
  check(near(u, -7.2f, 1e-3f), "дифференциальный отклик при сбросе ошибки");

  /* 7. Отрицательная ошибка - отрицательный выход (симметрия). */
  pid_reset(&pid);
  u = pid_update(&pid, -0.001f);
  check(near(u, -0.0322f, 1e-5f), "знак ошибки переносится в выход");

  /* 8. NaN на входе: нулевой выход, состояние сброшено. */
  pid_reset(&pid);
  u = pid_update(&pid, nanf(""));
  check(u == 0.0f, "NaN -> u = 0");
  u = pid_update(&pid, 0.001f);
  check(isfinite(u) && (u > 0.0f), "после NaN регулятор снова работает");

  /* 9. Подшаги 1 мс эквивалентны ручному циклу (как в модели). */
  {
    pid_t a;
    pid_t b;
    float ua;
    float ub;

    pid_init(&a);
    pid_init(&b);
    ua = pid_update_substeps(&a, 0.001f, 10U);
    ub = 0.0f;
    for (i = 0U; i < 10U; i++)
    {
      ub = pid_update(&b, 0.001f);
    }
    check(near(ua, ub, 1e-9f), "подшаги = 10 вызовов по 1 мс");
    check(near(a.i_term, b.i_term, 1e-9f), "интеграл одинаков при подшагах");
  }

  /* 10. Нулевое число подшагов - без изменений состояния. */
  pid_reset(&pid);
  u = pid_update_substeps(&pid, 0.001f, 0U);
  check(u == 0.0f && pid.i_term == 0.0f && pid.d_state == 0.0f,
        "0 подшагов не меняет регулятор");

  /* 11. Сброс обнуляет интеграл и производную. */
  (void)pid_update(&pid, 0.01f);
  pid_reset(&pid);
  u = pid_update(&pid, 0.0f);
  check(u == 0.0f, "после reset u(0) = 0");

  if (g_failures == 0)
  {
    printf("pid: все проверки пройдены\n");
    return 0;
  }

  printf("pid: провалено проверок: %d\n", g_failures);
  return 1;
}
