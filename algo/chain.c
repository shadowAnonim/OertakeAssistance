/**
  ******************************************************************************
  * @file    chain.c
  * @brief   Конвейер одного шага 10 мс (этап S6). См. algo/chain.h.
  ******************************************************************************
  */

#include <math.h>
#include <stddef.h>

#include "chain.h"
#include "model.h"
#include "params.h"

bool chain_input_valid(const chain_input_t *in)
{
  if (in == NULL)
  {
    return false;
  }

  /* Флаг достоверности ставит разбор кадра, но и сам сигнал проверяем:
   * NaN/Inf не должен пройти в модель и ПИД. */
  return in->delta_valid && in->speed_valid && in->yaw_valid
         && isfinite(in->delta_wheel_rad)
         && isfinite(in->speed_mps)
         && isfinite(in->yaw_rate_meas_rad_s);
}

void chain_init(chain_state_t *state)
{
  if (state == NULL)
  {
    return;
  }

  pid_init(&state->pid);

  state->mode = OA_MODE_MONITORING;
  state->out.t_ms = 0U;
  state->out.delta_wheel_rad = 0.0f;
  state->out.speed_mps = 0.0f;
  state->out.yaw_rate_meas_rad_s = 0.0f;
  state->out.yaw_rate_ref_rad_s = 0.0f;
  state->out.err_rad_s = 0.0f;
  state->out.u_rad = 0.0f;
  state->out.mode = state->mode;
  state->out.level = OA_LEVEL_NONE;
  state->out.recommendation_valid = false;
}

void chain_step(chain_state_t *state, const chain_input_t *in)
{
  chain_output_t *out;

  if ((state == NULL) || (in == NULL))
  {
    return;
  }

  out = &state->out;

  /* Входы копируются в результат всегда: лог показывает и то, что пришло
   * от датчиков, даже если решение по этим данным не выдаётся. */
  out->t_ms = in->t_ms;
  out->delta_wheel_rad = in->delta_wheel_rad;
  out->speed_mps = in->speed_mps;
  out->yaw_rate_meas_rad_s = in->yaw_rate_meas_rad_s;

  out->yaw_rate_ref_rad_s = 0.0f;
  out->err_rad_s = 0.0f;
  out->u_rad = 0.0f;
  out->level = OA_LEVEL_NONE;
  out->recommendation_valid = false;

  if (!chain_input_valid(in))
  {
    pid_reset(&state->pid);
    out->mode = state->mode;
    return;
  }

  state->mode = oa_mode_update(state->mode, in->delta_wheel_rad);
  out->mode = state->mode;

  out->yaw_rate_ref_rad_s = model_yaw_rate_ref(in->speed_mps,
                                               in->delta_wheel_rad);
  out->err_rad_s = out->yaw_rate_ref_rad_s - in->yaw_rate_meas_rad_s;

  if (state->mode != OA_MODE_TRACKING)
  {
    /* Ожидание: ПИД не работает, предупреждений нет. r_эт и e остаются
     * в результате - по ним в логе видно затухание после манёвра. */
    pid_reset(&state->pid);
    return;
  }

  out->u_rad = pid_update_substeps(&state->pid, out->err_rad_s,
                                   OA_PID_SUBSTEPS);
  out->level = oa_level_classify(out->err_rad_s);
  out->recommendation_valid = true;
}

const char *chain_mode_name(oa_mode_t mode)
{
  return (mode == OA_MODE_TRACKING) ? "TRACK" : "MONITOR";
}

const char *chain_level_name(oa_level_t level)
{
  switch (level)
  {
    case OA_LEVEL_WARN:
      return "WARN";

    case OA_LEVEL_DANGER:
      return "DANGER";

    case OA_LEVEL_NONE:
    default:
      return "NONE";
  }
}
