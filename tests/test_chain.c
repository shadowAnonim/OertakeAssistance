/**
  ******************************************************************************
  * @file    test_chain.c
  * @brief   Конвейер шага 10 мс (этап S6, уровень L1).
  ******************************************************************************
  * Проверяется сборка звеньев S5 в одну цепочку:
  *   режим по |δ| с гистерезисом, r_эт моделью, e = r_эт − r_изм,
  *   ПИД подшагами, уровень по |e|, поведение при недостоверных данных.
  *
  * Ожидаемые числа взяты из уже проверенных тестов S5 (model/pid/thresholds),
  * здесь проверяется именно передача данных между звеньями.
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "chain.h"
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

static chain_input_t make_input(uint32_t t_ms, float delta_rad, float speed_mps,
                                float yaw_rad_s, bool delta_ok, bool speed_ok,
                                bool yaw_ok)
{
  chain_input_t in;

  in.t_ms = t_ms;
  in.delta_wheel_rad = delta_rad;
  in.speed_mps = speed_mps;
  in.yaw_rate_meas_rad_s = yaw_rad_s;
  in.delta_valid = delta_ok;
  in.speed_valid = speed_ok;
  in.yaw_valid = yaw_ok;

  return in;
}

/* ПИД за 10 подшагов при неизменной ошибке: P + I + D-фильтр.
 * За подшаг D убывает как 8·e·0,9^n, поэтому к концу шага остаётся
 * 8·e·0,9^10 ≈ 2,79·e (в модели - так же). */
static float expected_first_step_u(float e)
{
  const float decay = 1.0f - (OA_PID_DT_S / OA_PID_TDIF_S);
  const float d_factor = (OA_PID_KD / OA_PID_TDIF_S)
                         * powf(decay, (float)OA_PID_SUBSTEPS);

  return (OA_PID_KP + (OA_PID_KI * OA_PID_DT_S * (float)OA_PID_SUBSTEPS)
          + d_factor) * e;
}

int main(void)
{
  chain_state_t state;
  chain_input_t in;
  float r_ref;
  float e;

  /* --- Начальное состояние ------------------------------------------------- */
  chain_init(&state);
  check(state.mode == OA_MODE_MONITORING, "после chain_init режим - ожидание");
  check(state.out.level == OA_LEVEL_NONE, "после chain_init уровня нет");
  check(!state.out.recommendation_valid, "после chain_init рекомендации нет");

  /* --- Ожидание: руль почти прямой ---------------------------------------- */
  in = make_input(10U, 0.020f, 20.0f, 0.0f, true, true, true);
  chain_step(&state, &in);
  check(state.out.mode == OA_MODE_MONITORING, "δ = 0,020 рад - ожидание");
  check(!state.out.recommendation_valid, "в ожидании рекомендации нет");
  check(state.out.u_rad == 0.0f, "в ожидании ПИД не работает (u = 0)");
  check(state.out.level == OA_LEVEL_NONE, "в ожидании уровня нет");
  check(fabsf(state.out.yaw_rate_ref_rad_s - model_yaw_rate_ref(20.0f, 0.020f))
            < 1e-6f,
        "r_эт считается и в ожидании (нужно для лога)");

  /* --- Вход в сопровождение ------------------------------------------------ */
  in = make_input(20U, 0.045f, 20.0f, 0.0f, true, true, true);
  chain_step(&state, &in);

  r_ref = model_yaw_rate_ref(20.0f, 0.045f);
  e = r_ref;

  check(state.out.mode == OA_MODE_TRACKING, "δ = 0,045 рад - сопровождение");
  check(state.out.recommendation_valid, "в сопровождении рекомендация есть");
  check(fabsf(state.out.yaw_rate_ref_rad_s - r_ref) < 1e-6f,
        "r_эт совпадает с model_yaw_rate_ref");
  check(fabsf(state.out.err_rad_s - e) < 1e-6f, "e = r_эт при нулевом рыскании");
  check(fabsf(state.out.u_rad - expected_first_step_u(e)) < 1e-4f,
        "первый шаг ПИД: u = (kp + ki·dt·10)·e");
  check(fabsf(state.out.u_rad) <= OA_PID_OUT_LIMIT_RAD, "u в пределах ±780°");

  /* --- Уровни по модулю ошибки --------------------------------------------- */
  in = make_input(30U, 0.045f, 20.0f, r_ref - 0.013f, true, true, true);
  chain_step(&state, &in);
  check(state.out.err_rad_s > OA_ERR_DANGER_RAD_S, "ошибка выше порога опасности");
  check(state.out.level == OA_LEVEL_DANGER, "|e| >= 0,012174 - \"Опасность\"");

  in = make_input(40U, 0.045f, 20.0f, r_ref - 0.009f, true, true, true);
  chain_step(&state, &in);
  check(state.out.level == OA_LEVEL_WARN,
        "|e| в (0,008116; 0,012174) - \"Внимание\"");

  in = make_input(50U, 0.045f, 20.0f, r_ref - 0.005f, true, true, true);
  chain_step(&state, &in);
  check(state.out.level == OA_LEVEL_NONE, "|e| <= 0,008116 - нормы достаточно");

  /* --- Гистерезис: 0,037 на вход, 0,030 на выход --------------------------- */
  in = make_input(60U, 0.032f, 20.0f, 0.0f, true, true, true);
  chain_step(&state, &in);
  check(state.out.mode == OA_MODE_TRACKING,
        "между порогами режим не меняется (остаётся сопровождение)");

  in = make_input(70U, 0.025f, 20.0f, 0.0f, true, true, true);
  chain_step(&state, &in);
  check(state.out.mode == OA_MODE_MONITORING, "δ = 0,025 рад - выход в ожидание");
  check(!state.out.recommendation_valid, "после выхода рекомендации нет");
  check(state.out.u_rad == 0.0f, "после выхода u = 0");

  in = make_input(80U, 0.032f, 20.0f, 0.0f, true, true, true);
  chain_step(&state, &in);
  check(state.out.mode == OA_MODE_MONITORING,
        "δ = 0,032 рад не поднимает режим (нужно 0,037)");

  in = make_input(90U, 0.037f, 20.0f, 0.0f, true, true, true);
  chain_step(&state, &in);
  check(state.out.mode == OA_MODE_TRACKING,
        "δ = 0,037 рад - вход в сопровождение");

  /* --- Недостоверные данные ------------------------------------------------ */
  in = make_input(100U, 0.045f, 20.0f, 0.0f, true, true, false);
  chain_step(&state, &in);
  check(!state.out.recommendation_valid,
        "рыскание недостоверно - рекомендации нет");
  check(state.out.u_rad == 0.0f, "рыскание недостоверно - u = 0");
  check(state.out.level == OA_LEVEL_NONE, "рыскание недостоверно - уровня нет");
  check(state.out.mode == OA_MODE_TRACKING, "режим при потере данных сохраняется");

  in = make_input(110U, 0.045f, 20.0f, 0.0f, true, false, true);
  chain_step(&state, &in);
  check(!state.out.recommendation_valid,
        "скорость недостоверна - рекомендации нет");

  in = make_input(120U, 0.045f, 20.0f, NAN, true, true, true);
  chain_step(&state, &in);
  check(!state.out.recommendation_valid, "NaN в рыскании - рекомендации нет");
  check(state.out.u_rad == 0.0f, "NaN в рыскании - u = 0");
  check(state.out.level == OA_LEVEL_NONE, "NaN в рыскании - без \"Опасности\"");

  in = make_input(130U, 0.045f, 20.0f, 0.0f, true, true, true);
  check(chain_input_valid(&in), "проверка входа: конечные значения дают true");
  in.yaw_rate_meas_rad_s = NAN;
  check(!chain_input_valid(&in), "проверка входа: NaN даёт false");

  /* --- После перерыва ПИД начинает заново ---------------------------------- */
  {
    chain_state_t fresh;
    chain_input_t tracking;

    chain_init(&fresh);
    tracking = make_input(200U, 0.045f, 20.0f, 0.0f, true, true, true);

    /* Один недостоверный шаг, затем прежний вход. На чистом состоянии
     * результат должен быть тем же: интеграл через перерыв не переносится. */
    chain_step(&state, &in);
    chain_step(&state, &tracking);
    chain_step(&fresh, &tracking);

    check(fabsf(state.out.u_rad - fresh.out.u_rad) < 1e-5f,
          "после перерыва ПИД стартует с нуля");
  }

  /* --- Имена для лога ------------------------------------------------------ */
  check(chain_mode_name(OA_MODE_MONITORING)[0] == 'M', "имя режима ожидания");
  check(chain_mode_name(OA_MODE_TRACKING)[0] == 'T', "имя режима сопровождения");
  check(chain_level_name(OA_LEVEL_NONE)[0] == 'N', "имя уровня NONE");
  check(chain_level_name(OA_LEVEL_WARN)[0] == 'W', "имя уровня WARN");
  check(chain_level_name(OA_LEVEL_DANGER)[0] == 'D', "имя уровня DANGER");

  if (g_failures != 0)
  {
    printf("провалов: %d\n", g_failures);
    return 1;
  }

  printf("chain: все проверки пройдены (r_эт(20; 0,045) = %.6f рад/с)\n",
         (double)r_ref);
  return 0;
}
