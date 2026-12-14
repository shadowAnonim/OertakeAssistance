/**
  ******************************************************************************
  * @file    model.c
  * @brief   Линейная эталонная модель: эталонная скорость рыскания (S5).
  ******************************************************************************
  */

#include <math.h>

#include "model.h"
#include "params.h"

float model_understeer_k(void)
{
  const float m = OA_VEHICLE_MASS_KG;
  const float l = OA_WHEELBASE_M;

  return (m / (l * l))
         * ((OA_DIST_REAR_M / OA_TIRE_STIFF_FRONT_NRAD)
            - (OA_DIST_FRONT_M / OA_TIRE_STIFF_REAR_NRAD));
}

float model_yaw_rate_ref(float v_mps, float delta_wheel_rad)
{
  float delta_road;
  float denom;
  float r;

  if (!isfinite(v_mps) || !isfinite(delta_wheel_rad))
  {
    return 0.0f;
  }

  /* Стоянка и "отрицательная скорость" (сбой датчика) - эталон нулевой:
   * делить не на что, а формула сама стремится к нулю при v -> 0. */
  if (v_mps <= 0.0f)
  {
    return 0.0f;
  }

  delta_road = delta_wheel_rad / OA_STEERING_RATIO;
  denom = OA_WHEELBASE_M * (1.0f + (model_understeer_k() * v_mps * v_mps));

  if (denom <= 0.0f)
  {
    return 0.0f;
  }

  r = (v_mps * delta_road) / denom;

  if (!isfinite(r))
  {
    return 0.0f;
  }

  return r;
}
