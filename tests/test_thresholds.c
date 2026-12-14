/**
  ******************************************************************************
  * @file    test_thresholds.c
  * @brief   Тесты режимов и уровней (этап S5, уровень L1).
  ******************************************************************************
  * Гистерезис: вход 0,037 рад, выход 0,030 рад. Уровни: норма 0,008116,
  * "Опасность" 0,012174 рад/с; между ними "Внимание".
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "params.h"
#include "thresholds.h"

static int g_failures;

static void check(bool condition, const char *what)
{
  if (!condition)
  {
    printf("FAIL: %s\n", what);
    g_failures++;
  }
}

int main(void)
{
  /* 1. Ниже порога старта сопровождение не начинается. */
  check(oa_mode_update(OA_MODE_MONITORING, 0.036f) == OA_MODE_MONITORING,
        "0,036 рад - ещё мониторинг");

  /* 2. Порог старта включительно. */
  check(oa_mode_update(OA_MODE_MONITORING, OA_STEER_START_RAD)
        == OA_MODE_TRACKING,
        "0,037 рад - начало сопровождения");

  /* 3. В зазоре гистерезиса остаёмся в сопровождении. */
  check(oa_mode_update(OA_MODE_TRACKING, 0.031f) == OA_MODE_TRACKING,
        "0,031 рад - ещё сопровождение");
  check(oa_mode_update(OA_MODE_TRACKING, OA_STEER_END_RAD)
        == OA_MODE_MONITORING,
        "0,030 рад - окончание сопровождения");

  /* 4. Дребезг на границе не переключает режим. */
  check(oa_mode_update(OA_MODE_TRACKING, 0.037f) == OA_MODE_TRACKING
        && oa_mode_update(OA_MODE_TRACKING, 0.0365f) == OA_MODE_TRACKING,
        "серия у границы не даёт дребезга");

  /* 5. Отрицательный угол - по модулю. */
  check(oa_mode_update(OA_MODE_MONITORING, -OA_STEER_START_RAD)
        == OA_MODE_TRACKING,
        "поворот вправо тоже запускает сопровождение");
  check(oa_mode_update(OA_MODE_TRACKING, -OA_STEER_END_RAD)
        == OA_MODE_MONITORING,
        "и завершает его");

  /* 6. Нечисловой угол режим не меняет. */
  check(oa_mode_update(OA_MODE_TRACKING, nanf("")) == OA_MODE_TRACKING,
        "NaN не сбрасывает режим");

  /* 7. Границы уровней: нижняя включительно в норму. */
  check(oa_level_classify(0.0f) == OA_LEVEL_NONE, "e = 0 - норма");
  check(oa_level_classify(OA_ERR_NORM_RAD_S) == OA_LEVEL_NONE,
        "0,008116 - ещё норма");
  check(oa_level_classify(0.008117f) == OA_LEVEL_WARN,
        "0,008117 - уже внимание");
  check(oa_level_classify(0.012173f) == OA_LEVEL_WARN,
        "0,012173 - ещё внимание");
  check(oa_level_classify(OA_ERR_DANGER_RAD_S) == OA_LEVEL_DANGER,
        "0,012174 - опасность включительно");

  /* 8. Модуль ошибки: знак не влияет на уровень. */
  check(oa_level_classify(-OA_ERR_DANGER_RAD_S) == OA_LEVEL_DANGER,
        "отрицательная ошибка тоже опасность");

  /* 9. Нечисловая ошибка - консервативно "Опасность". */
  check(oa_level_classify(nanf("")) == OA_LEVEL_DANGER,
        "NaN в ошибке -> опасность (не молчим)");

  if (g_failures == 0)
  {
    printf("thresholds: все проверки пройдены\n");
    return 0;
  }

  printf("thresholds: провалено проверок: %d\n", g_failures);
  return 1;
}
