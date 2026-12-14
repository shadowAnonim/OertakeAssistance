/**
  ******************************************************************************
  * @file    df11.c
  * @brief   Импульсы DF11 -> частота, угловая и линейная скорость (этап S3).
  ******************************************************************************
  */

#include "df11.h"

#include "sensor_params.h"

float df11_pulses_to_freq(uint32_t pulses, uint32_t dt_ms)
{
  if (dt_ms == 0u)
  {
    return 0.0f;
  }

  return ((float)pulses * 1000.0f) / (float)dt_ms;
}

float df11_freq_to_omega_n(float freq_hz, uint16_t teeth)
{
  if ((freq_hz <= 0.0f) || (teeth == 0u))
  {
    return 0.0f;
  }

  return (2.0f * OA_PI * freq_hz) / (float)teeth;
}

float df11_freq_to_omega(float freq_hz)
{
  return df11_freq_to_omega_n(freq_hz, (uint16_t)DF11_TEETH);
}

float df11_freq_to_speed(float freq_hz)
{
  return WHEEL_RADIUS_M * df11_freq_to_omega(freq_hz);
}

float df11_pulses_to_speed(uint32_t pulses, uint32_t dt_ms)
{
  return df11_freq_to_speed(df11_pulses_to_freq(pulses, dt_ms));
}

df11_status_t df11_check_freq(float freq_hz)
{
  /* Проверка через отрицание ловит и NaN. */
  if (!(freq_hz >= 0.0f))
  {
    return DF11_ERR_FREQ;
  }
  if (freq_hz > DF11_MAX_FREQ_HZ)
  {
    return DF11_ERR_FREQ;
  }

  return DF11_OK;
}
