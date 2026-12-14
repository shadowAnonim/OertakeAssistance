/**
  ******************************************************************************
  * @file    app_log.c
  * @brief   Строка журнала алгоритма в USART1 (этап S6).
  ******************************************************************************
  */

#include <stdio.h>

#include "app_log.h"

#include "sensor_params.h"
#include "uart_iface.h"

int app_log_format(char *buf, uint32_t size, uint32_t t_ms,
                   const chain_output_t *out, const char *state_name)
{
  const chain_output_t zero = {0};
  const chain_output_t *src = (out != NULL) ? out : &zero;
  const char *state = (state_name != NULL) ? state_name : "INIT";
  int written;

  if ((buf == NULL) || (size == 0U))
  {
    return 0;
  }

  written = snprintf(buf, (size_t)size,
                     "A t=%lu d=%.3f rref=%.3f rmeas=%.3f e=%.3f "
                     "u=%.3f st=%s lv=%s\r\n",
                     (unsigned long)t_ms,
                     (double)(src->delta_wheel_rad * OA_RAD_TO_DEG),
                     (double)(src->yaw_rate_ref_rad_s * OA_RAD_TO_DEG),
                     (double)(src->yaw_rate_meas_rad_s * OA_RAD_TO_DEG),
                     (double)(src->err_rad_s * OA_RAD_TO_DEG),
                     (double)(src->u_rad * OA_RAD_TO_DEG),
                     state,
                     chain_level_name(src->level));

  if (written < 0)
  {
    buf[0] = '\0';
    return 0;
  }

  if ((uint32_t)written >= size)
  {
    written = (int)(size - 1U);   /* строка обрезана - так и уйдёт в порт */
  }

  return written;
}

void app_log_write(uint32_t t_ms, const chain_output_t *out,
                   const char *state_name)
{
  char line[128];

  if (app_log_format(line, (uint32_t)sizeof(line), t_ms, out, state_name) > 0)
  {
    uart_if_puts(UART_IF_LOG, line);
  }
}
