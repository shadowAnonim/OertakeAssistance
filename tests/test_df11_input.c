/**
  ******************************************************************************
  * @file    test_df11_input.c
  * @brief   Канал скорости DF11 на пути датчиков (этап S8, уровень L2).
  ******************************************************************************
  * Проверяется сквозная цепочка без HAL:
  *   импульсы DF11 (pulse_iface) -> sensors/df11.c -> app_input -> конвейер.
  *
  * Сценарий:
  *   шаг 1: импульсы на всех колёсах разные -> берётся максимум (ТЗ §4.2);
  *   шаг 2: импульсов нет -> скорость 0, автомат входит в сопровождение;
  *   шаг 3: импульсы только на одном колесе -> скорость снова считается;
  *   шаг 4: «помеха» - частота выше DF11_MAX_FREQ_HZ -> канал отбракован,
  *          рекомендация не выдаётся.
  *
  * LWS и SMI700 подаются через подменные шины: проверяется, что скорость
  * пришла именно от DF11, а остальные каналы не пострадали.
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "app_input.h"
#include "bsp_sim_hooks.h"
#include "can_iface.h"
#include "df11.h"
#include "lws_can.h"
#include "params.h"
#include "pulse_iface.h"
#include "sensor_params.h"
#include "smi700.h"
#include "spi_iface.h"
#include "time_iface.h"
#include "uart_iface.h"

#define TEXT_LEN   4096U
#define LWS_RAW    26      /* 2,6° = 0,0454 рад: выше порога 0,037 рад */
#define SMI_RAW    50      /* 0,50 °/с */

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

static void put_i16_le(uint8_t *data, int16_t value)
{
  uint16_t raw = (uint16_t)value;

  data[0] = (uint8_t)(raw & 0xFFu);
  data[1] = (uint8_t)((raw >> 8) & 0xFFu);
}

/* Кадр LWS_Standard 0x2B0: угол 2,6°, скорость руля 0, статус OK. */
static void make_lws_frame(can_if_frame_t *frame)
{
  memset(frame, 0, sizeof(*frame));

  frame->id = LWS_CAN_ID_STD;
  frame->dlc = LWS_DLC;
  put_i16_le(&frame->data[0], (int16_t)LWS_RAW);
  frame->data[2] = 0u;                 /* скорость руля 0 °/с (не 0xFF) */
  frame->data[3] = LWS_STATUS_OK_BIT;
}

/* Кадр SMI700 с корректной CRC: статус OK, 0,50 °/с. */
static void make_smi_frame(uint8_t *frame)
{
  frame[0] = SMI700_STATUS_OK_BIT;
  put_i16_le(&frame[1], (int16_t)SMI_RAW);
  frame[3] = smi700_crc8(frame, 3u);
}

int main(void)
{
  static char text[TEXT_LEN];
  can_if_frame_t lws;
  uint8_t smi[SMI700_FRAME_LEN];
  const chain_output_t *out;
  float expected_max;
  float expected_delta;
  float expected_yaw;
  unsigned int i;

  /* 5 импульсов за 10 мс: 500 Гц, 48 зубьев, R = 0,3 м -> ~19,6 м/с. */
  expected_max = df11_pulses_to_speed(5U, TIME_IF_STEP_MS);
  expected_delta = (float)LWS_RAW * LWS_ANGLE_LSB_DEG * OA_DEG_TO_RAD;
  expected_yaw = (float)SMI_RAW / SMI700_LSB_PER_DPS * OA_DEG_TO_RAD;

  check((expected_max > 19.0f) && (expected_max < 20.0f),
        "контроль ожидания: 5 импульсов за 10 мс - около 19,6 м/с");

  iwdg_sim_reset();
  app_init();

  uart_sim_text(UART_IF_LOG, text, sizeof(text));
  check(strstr(text, "pulse=ok") != NULL, "счётчики DF11 поднялись");

  make_lws_frame(&lws);
  make_smi_frame(smi);
  spi_sim_set_response(smi, (uint16_t)sizeof(smi));

  /* --- Шаг 1: импульсы на всех колёсах, максимум - на FR -------------------- */
  check(can_sim_inject(&lws), "кадр LWS поставлен в приём");
  pulse_sim_add(PULSE_IF_WHEEL_FL, 2U);
  pulse_sim_add(PULSE_IF_WHEEL_FR, 5U);
  pulse_sim_add(PULSE_IF_WHEEL_RL, 1U);

  time_sim_advance_ms(TIME_IF_STEP_MS);
  app_poll();

  out = app_chain_output();
  check(near(out->speed_mps, expected_max, 1e-3f),
        "скорость - максимум по колёсам (FR, 5 импульсов)");
  check(near(out->delta_wheel_rad, expected_delta, 1e-4f),
        "угол руля пришёл из кадра LWS");
  check(near(out->yaw_rate_meas_rad_s, expected_yaw, 1e-4f),
        "рыскание пришло из кадра SMI700");
  check(app_state() == APP_STATE_MONITORING, "после первого шага - ожидание");

  /* --- Шаг 2: импульсов нет -> скорость 0, вход в сопровождение ------------ */
  time_sim_advance_ms(TIME_IF_STEP_MS);
  app_poll();

  out = app_chain_output();
  check(near(out->speed_mps, 0.0f, 1e-6f), "без импульсов скорость 0");
  check(app_state() == APP_STATE_TRACKING, "второй шаг - сопровождение");
  check(out->recommendation_valid, "рекомендация выдаётся");
  check(fabsf(out->u_rad) > 0.0f, "выход ПИД ненулевой");

  /* --- Шаг 3: импульсы только на одном колесе ------------------------------- */
  pulse_sim_add(PULSE_IF_WHEEL_FL, 5U);

  time_sim_advance_ms(TIME_IF_STEP_MS);
  app_poll();

  out = app_chain_output();
  check(near(out->speed_mps, expected_max, 1e-3f),
        "скорость считается по одному колесу");
  check(out->recommendation_valid, "в сопровождении рекомендация есть");

  /* --- Шаг 4: помеха - частота выше DF11_MAX_FREQ_HZ ------------------------ */
  /* 60 импульсов за 10 мс = 6000 Гц > 5000 Гц на всех каналах. */
  for (i = 0U; i < (uint32_t)PULSE_IF_WHEEL_COUNT; i++)
  {
    pulse_sim_add((pulse_if_wheel_t)i, 60U);
  }

  time_sim_advance_ms(TIME_IF_STEP_MS);
  app_poll();

  out = app_chain_output();
  check(!out->recommendation_valid, "помеха: рекомендация не выдаётся");
  check(near(out->u_rad, 0.0f, 1e-6f), "помеха: выход ПИД нулевой");
  check(near(out->speed_mps, 0.0f, 1e-6f), "помеха: скорость не подставлена");

  if (g_failures != 0)
  {
    printf("провалов: %d\n", g_failures);
    return 1;
  }

  printf("df11_input: все проверки пройдены (шагов %lu)\n",
         (unsigned long)app_step_count());
  return 0;
}
