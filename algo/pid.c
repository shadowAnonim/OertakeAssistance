/**
  ******************************************************************************
  * @file    pid.c
  * @brief   Дискретный ПИД-регулятор (S5), как блок DiskrPID_0 модели.
  ******************************************************************************
  */

#include <math.h>
#include <stddef.h>

#include "params.h"
#include "pid.h"

void pid_init(pid_t *pid)
{
  if (pid == NULL)
  {
    return;
  }

  pid->kp = OA_PID_KP;
  pid->ki = OA_PID_KI;
  pid->kd = OA_PID_KD;
  pid->dt = OA_PID_DT_S;
  pid->tdif = OA_PID_TDIF_S;
  pid->u_min = -OA_PID_OUT_LIMIT_RAD;
  pid->u_max = OA_PID_OUT_LIMIT_RAD;

  pid_reset(pid);
}

void pid_reset(pid_t *pid)
{
  if (pid == NULL)
  {
    return;
  }

  pid->i_term = 0.0f;
  pid->d_state = 0.0f;
}

float pid_update(pid_t *pid, float e)
{
  float p;
  float d;
  float i_new;
  float u;

  if (pid == NULL)
  {
    return 0.0f;
  }

  /* Нечисловая ошибка - сброс: лучше нулевой совет, чем NaN в стрелке. */
  if (!isfinite(e))
  {
    pid_reset(pid);
    return 0.0f;
  }

  p = pid->kp * e;

  /* Дифференциатор с фильтром, как TDisPID модели:
   *   X = X·(1 − tau/tdif) − e·kd·tau/tdif²;   D = X + e·kd/tdif.
   * При неизменной ошибке D стремится к нулю, после ступеньки - к kd/tdif·Δe
   * (с фильтром tdif). Именно эта форма даёт совпадение с моделью SimInTech. */
  d = 0.0f;
  if (pid->tdif > 0.0f)
  {
    pid->d_state = (pid->d_state * (1.0f - (pid->dt / pid->tdif)))
                   - (e * pid->kd * pid->dt / (pid->tdif * pid->tdif));
    d = pid->d_state + (e * pid->kd / pid->tdif);
  }
  else
  {
    pid->d_state = 0.0f;
  }

  i_new = pid->i_term + (pid->ki * pid->dt * e);
  u = p + i_new + d;

  /* Анти-windup: если выход упёрся в предел и ошибка тянет дальше -
   * интегратор не накапливаем (условное интегрирование). */
  if ((u > pid->u_max) && (e > 0.0f))
  {
    i_new = pid->i_term;
    u = pid->u_max;
  }
  else if ((u < pid->u_min) && (e < 0.0f))
  {
    i_new = pid->i_term;
    u = pid->u_min;
  }

  pid->i_term = i_new;

  if (!isfinite(u))
  {
    pid_reset(pid);
    return 0.0f;
  }

  if (u < pid->u_min)
  {
    u = pid->u_min;
  }
  else if (u > pid->u_max)
  {
    u = pid->u_max;
  }

  return u;
}

float pid_update_substeps(pid_t *pid, float e, unsigned int substeps)
{
  float u = 0.0f;
  unsigned int i;

  if ((pid == NULL) || (substeps == 0U))
  {
    return 0.0f;
  }

  for (i = 0U; i < substeps; i++)
  {
    u = pid_update(pid, e);
  }

  return u;
}
