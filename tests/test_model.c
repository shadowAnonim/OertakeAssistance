/**
  ******************************************************************************
  * @file    test_model.c
  * @brief   Тесты линейной эталонной модели r_эт (этап S5, уровень L1).
  ******************************************************************************
  * Контрольная точка (ТЗ, эталонная модель):
  *   v = 20 м/с, угол руля 0,037 рад  ->  r_эт ~ 0,0135 рад/с (+/-5 %).
  * Ожидаемое значение выведено независимо (в этом файле), а не взято из
  * реализации - иначе тест ничего не проверял бы.
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "model.h"
#include "params.h"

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
  /* Независимый расчёт K и r_эт по формуле из документации. */
  const float k_ref = (OA_VEHICLE_MASS_KG / (OA_WHEELBASE_M * OA_WHEELBASE_M))
                      * ((OA_DIST_REAR_M / OA_TIRE_STIFF_FRONT_NRAD)
                         - (OA_DIST_FRONT_M / OA_TIRE_STIFF_REAR_NRAD));
  const float delta = 0.037f;
  const float v = 20.0f;
  const float r_ref = v * (delta / OA_STEERING_RATIO)
                      / (OA_WHEELBASE_M * (1.0f + k_ref * v * v));
  float r;

  /* 1. Коэффициент недостаточной поворачиваемости ~8,82e-4 с²/м². */
  check(near(model_understeer_k(), 8.81834e-4f, 1e-8f),
        "K = (m/L^2)(b/C_f - a/C_r) ~ 8,82e-4");
  check(near(model_understeer_k(), k_ref, 1e-9f), "K совпадает с формулой");

  /* 2. Контрольная точка: 20 м/с, 0,037 рад -> ~0,0135 рад/с. */
  r = model_yaw_rate_ref(v, delta);
  check(near(r, 0.0135f, 0.05f * 0.0135f), "r_эт(20; 0,037) = 0,0135 +/-5 %");
  check(near(r, r_ref, 1e-6f), "r_эт совпадает с независимым расчётом");

  /* 3. Стоянка и сбои датчика скорости: эталон нулевой. */
  check(model_yaw_rate_ref(0.0f, delta) == 0.0f, "v = 0 -> r_эт = 0");
  check(model_yaw_rate_ref(-5.0f, delta) == 0.0f, "v < 0 (сбой) -> r_эт = 0");
  check(model_yaw_rate_ref(nanf(""), delta) == 0.0f, "v = NaN -> r_эт = 0");
  check(model_yaw_rate_ref(v, nanf("")) == 0.0f, "угол NaN -> r_эт = 0");

  /* 4. Знак: поворот влево положителен (ISO 8855). */
  check(near(model_yaw_rate_ref(v, -delta), -r, 1e-7f),
        "смена знака руля меняет знак r_эт");

  /* 5. Линейность по углу руля при малых углах. */
  check(near(model_yaw_rate_ref(v, 2.0f * delta), 2.0f * r, 1e-6f),
        "r_эт линейна по углу руля");

  /* 6. Скоростная характеристика: максимум при v = 1/sqrt(K) ~ 33,7 м/с.
   * Выше него сказывается недостаточная поворачиваемость (K·v²). */
  check(model_yaw_rate_ref(10.0f, delta) < r, "r_эт растёт со скоростью");
  check(model_yaw_rate_ref(30.0f, delta) > r, "r_эт растёт до ~34 м/с");
  check(model_yaw_rate_ref(60.0f, delta)
        < model_yaw_rate_ref(30.0f, delta),
        "выше 34 м/с r_эт падает: работает K·v²");

  /* 7. Угол колёс в 15 раз меньше угла руля: 1/15 учтён. */
  check(near(model_yaw_rate_ref(v, delta),
             v * (delta / 15.0f) / (OA_WHEELBASE_M * (1.0f + k_ref * v * v)),
             1e-6f),
        "передаточное число 15 учтено в r_эт");

  if (g_failures == 0)
  {
    printf("model: все проверки пройдены (K = %.6e, r_эт(20; 0,037) = %.6f рад/с)\n",
           (double)model_understeer_k(), (double)r);
    return 0;
  }

  printf("model: провалено проверок: %d\n", g_failures);
  return 1;
}
