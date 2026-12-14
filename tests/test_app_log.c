/**
  ******************************************************************************
  * @file    test_app_log.c
  * @brief   Конвейер в главном цикле и строка журнала (S6, уровень L2).
  ******************************************************************************
  * Проверяется то, чего не видно в юнит-тестах: шаг 10 мс вызывает конвейер,
  * автомат и печатает строку, которую можно разобрать скриптом:
  *
  *   A t=200 d=2.865 rref=0.774 rmeas=0.000 e=0.774 u=19.344 st=TRACK lv=NONE
  *
  * Входы подставляются тестовым хуком app_input_inject() в обход датчиков.
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "app_input.h"
#include "bsp_sim_hooks.h"
#include "chain.h"
#include "model.h"
#include "params.h"
#include "sensor_params.h"
#include "time_iface.h"
#include "uart_iface.h"

#define TEXT_LEN 16384U

static int g_failures;

static void check(bool condition, const char *what)
{
  if (!condition)
  {
    printf("FAIL: %s\n", what);
    g_failures++;
  }
}

static chain_input_t make_input(float delta_rad, float speed_mps,
                                float yaw_rad_s, bool valid)
{
  chain_input_t in;

  in.t_ms = 0U;
  in.delta_wheel_rad = delta_rad;
  in.speed_mps = speed_mps;
  in.yaw_rate_meas_rad_s = yaw_rad_s;
  in.delta_valid = valid;
  in.speed_valid = valid;
  in.yaw_valid = valid;

  return in;
}

/* Один шаг приложения с подставленными входами. */
static void step_with(const chain_input_t *in)
{
  app_input_inject(in);
  time_sim_advance_ms(TIME_IF_STEP_MS);
  app_poll();
}

/* Число вхождений подстроки. */
static unsigned int count_of(const char *text, const char *pattern)
{
  unsigned int count = 0U;
  const char *cursor = text;

  while ((cursor = strstr(cursor, pattern)) != NULL)
  {
    count++;
    cursor += strlen(pattern);
  }

  return count;
}

/* Последняя строка журнала алгоритма (или NULL). */
static const char *last_line(const char *text)
{
  const char *cursor = text;
  const char *found = NULL;

  while ((cursor = strstr(cursor, "A t=")) != NULL)
  {
    found = cursor;
    cursor += 4;
  }

  return found;
}

int main(void)
{
  static char text[TEXT_LEN];
  chain_input_t in;
  const char *line;
  unsigned long t_ms = 0U;
  float r_ref;
  float d = 0.0f;
  float rref = 0.0f;
  float rmeas = 0.0f;
  float e = 0.0f;
  float u = 0.0f;
  char state[10] = {0};
  char level[10] = {0};
  unsigned int i;

  r_ref = model_yaw_rate_ref(20.0f, 0.037f);

  iwdg_sim_reset();
  app_init();

  uart_sim_text(UART_IF_LOG, text, sizeof(text));
  check(strstr(text, "src=sensors") != NULL, "источник данных - датчики");
  check(strstr(text, "st=INIT") != NULL, "первая строка лога - INIT");

  /* --- Входы в сопровождении: 20 шагов ------------------------------------- */
  uart_sim_reset();

  for (i = 0U; i < 20U; i++)
  {
    in = make_input(0.037f, 20.0f, r_ref - 0.005f, true);
    step_with(&in);
  }

  uart_sim_text(UART_IF_LOG, text, sizeof(text));

  check(count_of(text, "A t=") == 20U, "20 шагов - 20 строк журнала");
  check(strstr(text, "st=MONITOR") != NULL, "первый шаг - ожидание");
  check(strstr(text, "st=TRACK") != NULL, "далее сопровождение");
  check(strstr(text, "lv=NONE") != NULL, "уровень в норме");
  check(strstr(text, "nan") == NULL, "в журнале нет nan");
  check(strstr(text, "inf") == NULL, "в журнале нет inf");

  line = last_line(text);
  check(line != NULL, "строка журнала найдена");

  if (line != NULL)
  {
    check(sscanf(line, "A t=%lu d=%f rref=%f rmeas=%f e=%f u=%f st=%9s lv=%9s",
                 &t_ms, &d, &rref, &rmeas, &e, &u, state, level) == 8,
          "строка разбирается по ключам");

    check(t_ms == 200U, "время последней строки 200 мс");
    check(fabsf(d - (0.037f * OA_RAD_TO_DEG)) < 0.01f, "d - угол руля в градусах");
    check(fabsf(rref - (r_ref * OA_RAD_TO_DEG)) < 0.01f,
          "rref - r_эт в °/с");
    check(fabsf(rmeas - ((r_ref - 0.005f) * OA_RAD_TO_DEG)) < 0.01f,
          "rmeas - измеренное рыскание в °/с");
    check(fabsf(e - (0.005f * OA_RAD_TO_DEG)) < 0.01f, "e = r_эт − r_изм");
    check(fabsf(u - (OA_PID_KP * 0.005f * OA_RAD_TO_DEG)) < 0.3f,
          "u - выход ПИД в градусах");
    check(strcmp(state, "TRACK") == 0, "состояние TRACK");
    check(strcmp(level, "NONE") == 0, "уровень NONE");
  }

  /* --- Потеря данных: 60 шагов --------------------------------------------- */
  uart_sim_reset();

  for (i = 0U; i < 60U; i++)
  {
    in = make_input(0.05f, 20.0f, 0.0f, false);
    step_with(&in);
  }

  uart_sim_text(UART_IF_LOG, text, sizeof(text));

  check(strstr(text, "st=FAULT") != NULL, "0,5 с без данных - FAULT в журнале");

  line = last_line(text);
  check(line != NULL, "последняя строка после отказа найдена");

  if (line != NULL)
  {
    check(strstr(line, "lv=NONE") != NULL, "в отказе уровня нет");
  }

  /* --- Данные вернулись: снова сопровождение -------------------------------- */
  uart_sim_reset();

  for (i = 0U; i < 3U; i++)
  {
    in = make_input(0.05f, 20.0f, 0.013507f, true);
    step_with(&in);
  }

  uart_sim_text(UART_IF_LOG, text, sizeof(text));
  check(strstr(text, "st=TRACK") != NULL, "после отказа снова сопровождение");
  check(app_transition_count() > 0U, "переходы состояний учтены");

  if (g_failures != 0)
  {
    printf("провалов: %d\n", g_failures);
    return 1;
  }

  printf("app log: все проверки пройдены (шагов %lu)\n",
         (unsigned long)app_step_count());
  return 0;
}
