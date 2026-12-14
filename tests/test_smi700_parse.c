/**
  ******************************************************************************
  * @file    test_smi700_parse.c
  * @brief   Тесты разбора кадра SMI700 (этап S3, уровень L1).
  ******************************************************************************
  * Формат кадра PROVISIONAL: статус, int16 LSB-first
  * с разрешением 100 LSB/(°/с), CRC-8 (полином 0x07).
  ******************************************************************************
  */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "sensor_params.h"
#include "smi700.h"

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

static void put_i16(uint8_t *data, int16_t value)
{
  uint16_t raw = (uint16_t)value;

  data[0] = (uint8_t)(raw & 0xFFu);
  data[1] = (uint8_t)((raw >> 8) & 0xFFu);
}

/* Кадр с корректной CRC: статус, «сырое» значение, CRC по первым трём байтам. */
static void make_frame(uint8_t *frame, uint8_t status, int16_t raw)
{
  frame[0] = status;
  put_i16(&frame[1], raw);
  frame[3] = smi700_crc8(frame, 3u);
}

int main(void)
{
  uint8_t frame[SMI700_FRAME_LEN] = {0};
  smi700_sample_t sample;
  smi700_status_t status;
  const uint8_t good = SMI700_STATUS_OK_BIT;

  /* 1. Нулевая угловая скорость. */
  make_frame(frame, good, 0);
  status = smi700_parse(frame, SMI700_FRAME_LEN, 500u, &sample);
  check(status == SMI700_OK, "нулевой кадр принят");
  check(near(sample.yaw_rate_deg_s, 0.0f, 1e-6f), "нулевая скорость рыскания");
  check(sample.ok && !sample.saturated, "статус в норме");
  check(sample.t_ms == 500u, "время кадра перенесено");

  /* 2. +300 °/с: верхняя граница диапазона. */
  make_frame(frame, good, 30000);
  status = smi700_parse(frame, SMI700_FRAME_LEN, 0u, &sample);
  check(status == SMI700_OK, "+300 °/с принято");
  check(near(sample.yaw_rate_deg_s, 300.0f, 1e-4f), "+300 °/с");
  check(near(sample.yaw_rate_rad_s, 300.0f * OA_DEG_TO_RAD, 1e-5f),
        "перевод в рад/с");

  /* 3. -300 °/с. */
  make_frame(frame, good, -30000);
  status = smi700_parse(frame, SMI700_FRAME_LEN, 0u, &sample);
  check(status == SMI700_OK, "-300 °/с принято");
  check(near(sample.yaw_rate_deg_s, -300.0f, 1e-4f), "-300 °/с");

  /* 4. Один LSB = 0,01 °/с. */
  make_frame(frame, good, 1);
  status = smi700_parse(frame, SMI700_FRAME_LEN, 0u, &sample);
  check(status == SMI700_OK, "один LSB принят");
  check(near(sample.yaw_rate_deg_s, 0.01f, 1e-6f), "100 LSB/(°/с)");

  /* 5. Флаг насыщения не мешает разбору. */
  make_frame(frame, (uint8_t)(good | SMI700_STATUS_SAT_BIT), 4000);
  status = smi700_parse(frame, SMI700_FRAME_LEN, 0u, &sample);
  check(status == SMI700_OK, "кадр с насыщением принят");
  check(sample.saturated, "флаг SAT выставлен");

  /* 6. Испорченная контрольная сумма. */
  make_frame(frame, good, 1000);
  frame[3] = (uint8_t)(frame[3] ^ 0x5Au);
  check(smi700_parse(frame, SMI700_FRAME_LEN, 0u, &sample) == SMI700_ERR_CRC,
        "плохая CRC отвергнута");

  /* 7. Неверная длина кадра. */
  make_frame(frame, good, 1000);
  check(smi700_parse(frame, 3u, 0u, &sample) == SMI700_ERR_LEN,
        "длина 3 отвергнута");
  check(smi700_parse(frame, 5u, 0u, &sample) == SMI700_ERR_LEN,
        "длина 5 отвергнута");

  /* 8. OK = 0. */
  make_frame(frame, 0u, 1000);
  check(smi700_parse(frame, SMI700_FRAME_LEN, 0u, &sample) == SMI700_ERR_STATUS,
        "OK = 0 - ошибка статуса");

  /* 9. Выход за ±300 °/с. */
  make_frame(frame, good, 30001);
  check(smi700_parse(frame, SMI700_FRAME_LEN, 0u, &sample) == SMI700_ERR_RANGE,
        "300,01 °/с отвергнуто");
  make_frame(frame, good, -30001);
  check(smi700_parse(frame, SMI700_FRAME_LEN, 0u, &sample) == SMI700_ERR_RANGE,
        "-300,01 °/с отвергнуто");

  /* 10. Нулевые указатели. */
  check(smi700_parse(NULL, SMI700_FRAME_LEN, 0u, &sample) == SMI700_ERR_NULL,
        "NULL-кадр отвергнут");
  check(smi700_parse(frame, SMI700_FRAME_LEN, 0u, NULL) == SMI700_ERR_NULL,
        "NULL-приёмник отвергнут");

  /* 11. Эталонный вектор CRC-8/ATM: "123456789" -> 0xF4. */
  {
    const uint8_t vector[9] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};

    check(smi700_crc8(vector, 9u) == 0xF4u, "CRC-8 совпадает с эталоном");
  }

  if (g_failures == 0)
  {
    printf("smi700_parse: все проверки пройдены\n");
    return 0;
  }

  printf("smi700_parse: провалено проверок: %d\n", g_failures);
  return 1;
}
