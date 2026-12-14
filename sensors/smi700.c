/**
  ******************************************************************************
  * @file    smi700.c
  * @brief   Разбор кадра SMI700 (этап S3). См. sensors/smi700.h.
  ******************************************************************************
  * Раскладка кадра - PROVISIONAL: публичный datasheet Bosch SMI700 под NDA.
  * Всё, что зависит от формата, собрано в этом файле.
  ******************************************************************************
  */

#include "smi700.h"

#include <string.h>

#include "sensor_params.h"

/* Знаковое 16-битное число, младший байт первым. */
static int16_t read_i16_le(const uint8_t *data)
{
  uint16_t raw = (uint16_t)data[0] | (uint16_t)((uint16_t)data[1] << 8);

  if (raw <= 0x7FFFu)
  {
    return (int16_t)raw;
  }
  return (int16_t)((int32_t)raw - 0x10000);
}

uint8_t smi700_crc8(const uint8_t *data, uint16_t len)
{
  uint8_t crc = 0u;
  uint16_t i;
  uint8_t bit;

  if (data == NULL)
  {
    return 0u;
  }

  for (i = 0u; i < len; i++)
  {
    crc ^= data[i];
    for (bit = 0u; bit < 8u; bit++)
    {
      if ((crc & 0x80u) != 0u)
      {
        crc = (uint8_t)((uint8_t)(crc << 1) ^ 0x07u);
      }
      else
      {
        crc = (uint8_t)(crc << 1);
      }
    }
  }

  return crc;
}

smi700_status_t smi700_parse(const uint8_t *frame, uint16_t len,
                             uint32_t t_ms, smi700_sample_t *out)
{
  int16_t raw;
  uint8_t status;
  int32_t limit;

  if ((out == NULL) || (frame == NULL))
  {
    return SMI700_ERR_NULL;
  }

  memset(out, 0, sizeof(*out));
  out->t_ms = t_ms;

  if (len != SMI700_FRAME_LEN)
  {
    return SMI700_ERR_LEN;
  }

  status = frame[0];
  out->ok = ((status & SMI700_STATUS_OK_BIT) != 0u);
  out->saturated = ((status & SMI700_STATUS_SAT_BIT) != 0u);

  /* Контрольная сумма по первым трём байтам (см. smi700.h). */
  if (frame[3] != smi700_crc8(frame, 3u))
  {
    return SMI700_ERR_CRC;
  }
  if (!out->ok)
  {
    return SMI700_ERR_STATUS;
  }

  raw = read_i16_le(&frame[1]);

  /* 300 °/с × 100 LSB/(°/с) = 30000 «сырых» единиц. */
  limit = (int32_t)(SMI700_RANGE_DPS * SMI700_LSB_PER_DPS);
  if (((int32_t)raw > limit) || ((int32_t)raw < -limit))
  {
    return SMI700_ERR_RANGE;
  }

  out->yaw_rate_deg_s = (float)raw / SMI700_LSB_PER_DPS;
  out->yaw_rate_rad_s = out->yaw_rate_deg_s * OA_DEG_TO_RAD;

  return SMI700_OK;
}
