/**
  ******************************************************************************
  * @file    thresholds.c
  * @brief   Режимы сопровождения и уровни предупреждения (S5).
  ******************************************************************************
  */

#include <math.h>

#include "params.h"
#include "thresholds.h"

oa_mode_t oa_mode_update(oa_mode_t mode, float delta_wheel_rad)
{
  float magnitude;

  if (!isfinite(delta_wheel_rad))
  {
    return mode;
  }

  magnitude = fabsf(delta_wheel_rad);

  if (mode == OA_MODE_TRACKING)
  {
    /* Выход только по нижнему порогу - зазор 0,007 рад гасит дребезг. */
    if (magnitude <= OA_STEER_END_RAD)
    {
      return OA_MODE_MONITORING;
    }

    return OA_MODE_TRACKING;
  }

  if (magnitude >= OA_STEER_START_RAD)
  {
    return OA_MODE_TRACKING;
  }

  return OA_MODE_MONITORING;
}

oa_level_t oa_level_classify(float err_rad_s)
{
  float magnitude;

  if (!isfinite(err_rad_s))
  {
    return OA_LEVEL_DANGER;
  }

  magnitude = fabsf(err_rad_s);

  if (magnitude >= OA_ERR_DANGER_RAD_S)
  {
    return OA_LEVEL_DANGER;
  }

  if (magnitude > OA_ERR_NORM_RAD_S)
  {
    return OA_LEVEL_WARN;
  }

  return OA_LEVEL_NONE;
}
