/**
  ******************************************************************************
  * @file    test_lws_parse.c
  * @brief   Тесты разбора кадров LWS (этап S3, уровень L1).
  ******************************************************************************
  * Протокол взят из datasheet Bosch Motorsport LWS:
  * ID 0x2B0, DLC 5, угол int16 LSB-first 0,1°/бит, скорость uint8 4 °/с,
  * статус в байте 3 (OK/CAL/TRIM), команды калибровки в кадре 0x7C0.
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "lws_can.h"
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

/* Младший байт первым - как передаёт датчик. */
static void put_i16(uint8_t *data, int16_t value)
{
  uint16_t raw = (uint16_t)value;

  data[0] = (uint8_t)(raw & 0xFFu);
  data[1] = (uint8_t)((raw >> 8) & 0xFFu);
}

static void make_frame(uint8_t *data, int16_t angle_raw, uint8_t speed_raw,
                       uint8_t status)
{
  put_i16(data, angle_raw);
  data[2] = speed_raw;
  data[3] = status;
  data[4] = 0u;
}

int main(void)
{
  uint8_t frame[8] = {0};
  lws_sample_t sample;
  lws_status_t status;
  const uint8_t good = LWS_STATUS_OK_BIT | LWS_STATUS_CAL_BIT |
                       LWS_STATUS_TRIM_BIT;

  /* 1. Нулевой угол, нулевая скорость, все статусы в норме. */
  make_frame(frame, 0, 0u, good);
  status = lws_parse(LWS_CAN_ID_STD, LWS_DLC, frame, 1000u, &sample);
  check(status == LWS_OK, "кадр в норме разобран");
  check(near(sample.angle_rad, 0.0f, 1e-6f), "нулевой угол");
  check(near(sample.speed_deg_s, 0.0f, 1e-6f), "нулевая скорость");
  check(sample.speed_valid && sample.ok && sample.calibrated && sample.trimmed,
        "статусные флаги выставлены");
  check(sample.t_ms == 1000u, "время кадра перенесено");

  /* 2. Максимальный положительный угол +780°. */
  make_frame(frame, 7800, 0u, good);
  status = lws_parse(LWS_CAN_ID_STD, LWS_DLC, frame, 0u, &sample);
  check(status == LWS_OK, "+780° принят");
  check(near(sample.angle_deg, 780.0f, 0.001f), "+780° в градусах");

  /* 3. Максимальный отрицательный угол -780°. */
  make_frame(frame, -7800, 0u, good);
  status = lws_parse(LWS_CAN_ID_STD, LWS_DLC, frame, 0u, &sample);
  check(status == LWS_OK, "-780° принят");
  check(near(sample.angle_deg, -780.0f, 0.001f), "-780° в градусах");

  /* 4. Один «сырой» шаг = 0,1° = 0,001745 рад. */
  make_frame(frame, 1, 0u, good);
  status = lws_parse(LWS_CAN_ID_STD, LWS_DLC, frame, 0u, &sample);
  check(status == LWS_OK, "один шаг угла принят");
  check(near(sample.angle_deg, 0.1f, 1e-5f), "0,1°/бит по углу");
  check(near(sample.angle_rad, 0.1f * OA_DEG_TO_RAD, 1e-6f), "перевод угла в рад");

  /* 5. Один «сырой» шаг скорости = 4 °/с. */
  make_frame(frame, 0, 1u, good);
  status = lws_parse(LWS_CAN_ID_STD, LWS_DLC, frame, 0u, &sample);
  check(status == LWS_OK, "скорость 4 °/с принята");
  check(near(sample.speed_deg_s, 4.0f, 1e-5f), "4 °/с на бит");
  check(near(sample.speed_rad_s, 4.0f * OA_DEG_TO_RAD, 1e-6f),
        "перевод скорости в рад/с");

  /* 6. Sentinel скорости 0xFF: угол годен, скорость недостоверна. */
  make_frame(frame, 100, LWS_SPEED_INVALID_RAW, good);
  status = lws_parse(LWS_CAN_ID_STD, LWS_DLC, frame, 0u, &sample);
  check(status == LWS_OK, "sentinel скорости не ломает кадр");
  check(!sample.speed_valid, "скорость помечена недостоверной");
  check(near(sample.angle_deg, 10.0f, 1e-5f), "угол при этом верный");

  /* 7. Sentinel угла 0x7FFF при OK = 1. */
  make_frame(frame, (int16_t)LWS_ANGLE_INVALID_RAW, 0u, good);
  status = lws_parse(LWS_CAN_ID_STD, LWS_DLC, frame, 0u, &sample);
  check(status == LWS_ERR_INVALID, "0x7FFF - недостоверный угол");

  /* 8. OK = 0: внутренняя неисправность, угол не выдаётся. */
  make_frame(frame, 100, 1u, 0u);
  status = lws_parse(LWS_CAN_ID_STD, LWS_DLC, frame, 0u, &sample);
  check(status == LWS_ERR_STATUS, "OK = 0 - код ошибки статуса");
  check(near(sample.angle_deg, 0.0f, 1e-6f), "при ошибке угол не заполняется");
  check(sample.calibrated == false, "флаг CAL прочитан");

  /* 9. Датчик не калиброван, но данные годны (OK = 1, CAL = 0). */
  make_frame(frame, 50, 2u, LWS_STATUS_OK_BIT | LWS_STATUS_TRIM_BIT);
  status = lws_parse(LWS_CAN_ID_STD, LWS_DLC, frame, 0u, &sample);
  check(status == LWS_OK, "некалиброванный, но валидный кадр принят");
  check(!sample.calibrated && sample.trimmed && sample.ok,
        "CAL = 0 виден в результате");

  /* 10. Чужой идентификатор. */
  make_frame(frame, 0, 0u, good);
  status = lws_parse(0x123u, LWS_DLC, frame, 0u, &sample);
  check(status == LWS_ERR_ID, "чужой ID отвергнут");

  /* 11. Короткий кадр. */
  status = lws_parse(LWS_CAN_ID_STD, 4u, frame, 0u, &sample);
  check(status == LWS_ERR_DLC, "DLC < 5 отвергнут");

  /* 12. Нулевые указатели. */
  check(lws_parse(LWS_CAN_ID_STD, LWS_DLC, frame, 0u, NULL) == LWS_ERR_NULL,
        "NULL-приёмник отвергнут");
  check(lws_parse(LWS_CAN_ID_STD, LWS_DLC, NULL, 0u, &sample) == LWS_ERR_NULL,
        "NULL-данные отвергнуты");

  /* 13. Выход за диапазон ±780°. */
  make_frame(frame, 8000, 0u, good);
  check(lws_parse(LWS_CAN_ID_STD, LWS_DLC, frame, 0u, &sample) == LWS_ERR_RANGE,
        "угол больше 780° отвергнут");
  make_frame(frame, -8001, 0u, good);
  check(lws_parse(LWS_CAN_ID_STD, LWS_DLC, frame, 0u, &sample) == LWS_ERR_RANGE,
        "угол меньше -780° отвергнут");

  /* 14. Команды калибровки: кадр 0x7C0, один байт. */
  {
    uint8_t dlc = 0u;

    frame[0] = 0u;
    frame[1] = 0u;
    check(!lws_build_cmd(LWS_CCW_ZERO, NULL, &dlc), "NULL-буфер отвергнут");
    check(lws_build_zero_cmd(frame, &dlc), "команда обнуления собрана");
    check(dlc == 1u && frame[0] == LWS_CCW_ZERO, "обнуление: CCW = 0x03");
    check(lws_build_reset_cal_cmd(frame, &dlc), "команда сброса калибровки собрана");
    check(dlc == 1u && frame[0] == LWS_CCW_RESET_CAL, "сброс: CCW = 0x05");
    check(lws_build_cmd(0x77u, frame, &dlc) && frame[0] == 0x77u,
          "произвольный код CCW");
  }

  if (g_failures == 0)
  {
    printf("lws_parse: все проверки пройдены\n");
    return 0;
  }

  printf("lws_parse: провалено проверок: %d\n", g_failures);
  return 1;
}
