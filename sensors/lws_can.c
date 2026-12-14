/**
  ******************************************************************************
  * @file    lws_can.c
  * @brief   Разбор кадров LWS (этап S3). См. sensors/lws_can.h.
  ******************************************************************************
  */

#include "lws_can.h"

#include <string.h>

#include "sensor_params.h"

/* Верхняя граница угла в «сырых» единицах: 780° / 0,1° = 7800. */
#define LWS_ANGLE_RAW_MAX   ((int32_t)(LWS_ANGLE_MAX_DEG / LWS_ANGLE_LSB_DEG))

/* Знаковое 16-битное число, младший байт первым (LSB, Intel). */
static int16_t read_i16_le(const uint8_t *data)
{
  uint16_t raw = (uint16_t)data[0] | (uint16_t)((uint16_t)data[1] << 8);

  /* Знаковое представление без опоры на implementation-defined приведение. */
  if (raw <= 0x7FFFu)
  {
    return (int16_t)raw;
  }
  return (int16_t)((int32_t)raw - 0x10000);
}

lws_status_t lws_parse(uint32_t id, uint8_t dlc, const uint8_t *data,
                       uint32_t t_ms, lws_sample_t *out)
{
  int16_t angle_raw;
  uint8_t status;
  uint8_t speed_raw;

  if ((out == NULL) || (data == NULL))
  {
    return LWS_ERR_NULL;
  }

  /* Заполняем только служебные поля: угол при ошибке остаётся нулевым. */
  memset(out, 0, sizeof(*out));
  out->t_ms = t_ms;

  if (id != LWS_CAN_ID_STD)
  {
    return LWS_ERR_ID;
  }
  if (dlc < LWS_DLC)
  {
    return LWS_ERR_DLC;
  }

  /* Статусные биты разбираем всегда: по ним видно причину отказа. */
  status = data[3];
  out->ok = ((status & LWS_STATUS_OK_BIT) != 0u);
  out->calibrated = ((status & LWS_STATUS_CAL_BIT) != 0u);
  out->trimmed = ((status & LWS_STATUS_TRIM_BIT) != 0u);

  /* Скорость может быть недостоверной и при живом угле: это не ошибка кадра. */
  speed_raw = data[2];
  if (speed_raw != (uint8_t)LWS_SPEED_INVALID_RAW)
  {
    out->speed_valid = true;
    out->speed_deg_s = (float)speed_raw * LWS_SPEED_LSB_DEGS;
    out->speed_rad_s = out->speed_deg_s * OA_DEG_TO_RAD;
  }

  if (!out->ok)
  {
    return LWS_ERR_STATUS;
  }

  angle_raw = read_i16_le(data);

  if ((uint16_t)angle_raw == (uint16_t)LWS_ANGLE_INVALID_RAW)
  {
    return LWS_ERR_INVALID;
  }
  if (((int32_t)angle_raw > LWS_ANGLE_RAW_MAX) ||
      ((int32_t)angle_raw < -LWS_ANGLE_RAW_MAX))
  {
    return LWS_ERR_RANGE;
  }

  out->angle_deg = (float)angle_raw * LWS_ANGLE_LSB_DEG;
  out->angle_rad = out->angle_deg * OA_DEG_TO_RAD;

  return LWS_OK;
}

bool lws_build_cmd(uint8_t ccw, uint8_t *data, uint8_t *dlc)
{
  if ((data == NULL) || (dlc == NULL))
  {
    return false;
  }

  data[0] = ccw;
  *dlc = 1u;

  return true;
}

bool lws_build_zero_cmd(uint8_t *data, uint8_t *dlc)
{
  return lws_build_cmd(LWS_CCW_ZERO, data, dlc);
}

bool lws_build_reset_cal_cmd(uint8_t *data, uint8_t *dlc)
{
  return lws_build_cmd(LWS_CCW_RESET_CAL, data, dlc);
}
