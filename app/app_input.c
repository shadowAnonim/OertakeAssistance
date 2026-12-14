/**
  ******************************************************************************
  * @file    app_input.c
  * @brief   Входные данные шага: датчики или профиль эмуляции (этап S6).
  ******************************************************************************
  */

#include <string.h>

#include "app_input.h"

#include "can_iface.h"
#include "df11.h"
#include "lws_can.h"
#include "pulse_iface.h"
#include "sensor_params.h"
#include "smi700.h"
#include "spi_iface.h"
#include "time_iface.h"

#if defined(OA_DATA_SOURCE_CSV)
#include "oa_profile.h"
#endif

/* Последние достоверные отсчёты датчиков и время их прихода. */
typedef struct
{
  bool     lws_seen;
  float    delta_rad;
  uint32_t lws_t_ms;

  bool     smi_seen;
  float    yaw_rad_s;
  uint32_t smi_t_ms;

  float    speed_mps;
  uint32_t df11_t_ms;
  bool     speed_valid;
} sensor_cache_t;

static sensor_cache_t s_cache;

static bool          s_inject_pending;
static chain_input_t s_injected;

#if defined(OA_DATA_SOURCE_CSV)
static uint32_t s_profile_index;
#endif

void app_input_init(void)
{
  memset(&s_cache, 0, sizeof(s_cache));

  s_inject_pending = false;
  memset(&s_injected, 0, sizeof(s_injected));

#if defined(OA_DATA_SOURCE_CSV)
  s_profile_index = 0U;
#endif
}

bool app_input_emu_active(void)
{
#if defined(OA_DATA_SOURCE_CSV)
  return true;
#else
  return false;
#endif
}

void app_input_inject(const chain_input_t *in)
{
  if (in == NULL)
  {
    s_inject_pending = false;
    return;
  }

  s_injected = *in;
  s_inject_pending = true;
}

#if !defined(OA_DATA_SOURCE_CSV)

/* Забрать из очереди CAN все кадры LWS и запомнить последний достоверный. */
static void poll_lws(uint32_t now_ms)
{
  can_if_frame_t frame;
  lws_sample_t sample;

  while (can_if_receive(&frame))
  {
    if (lws_parse(frame.id, frame.dlc, frame.data, frame.t_ms, &sample) == LWS_OK)
    {
      s_cache.delta_rad = sample.angle_rad;
      s_cache.lws_t_ms = now_ms;
      s_cache.lws_seen = true;
    }
  }
}

/* Один обмен SPI: младший разряд - «прочитать отсчёт SMI700». */
static void poll_smi700(uint32_t now_ms)
{
  uint8_t tx[SMI700_FRAME_LEN] = {0};
  uint8_t rx[SMI700_FRAME_LEN] = {0};
  smi700_sample_t sample;
  bool transferred;

  spi_if_cs(true);
  transferred = spi_if_transfer(tx, rx, (uint16_t)SMI700_FRAME_LEN);
  spi_if_cs(false);

  if (transferred
      && (smi700_parse(rx, (uint16_t)SMI700_FRAME_LEN, now_ms, &sample) == SMI700_OK))
  {
    s_cache.yaw_rad_s = sample.yaw_rate_rad_s;
    s_cache.smi_t_ms = now_ms;
    s_cache.smi_seen = true;
  }
}

/* Импульсы DF11 с прошлого шага -> скорость автомобиля, м/с.
 * Действительный канал - максимальный по модулю (ТЗ §4.2): на прямой и в
 * повороте колёса дают разную частоту, берём самое быстрое. Канал с частотой
 * вне 0..DF11_MAX_FREQ_HZ (помеха) не учитывается. Нет импульсов - скорость 0:
 * стоянка от «датчик молчит» без S4 не отличается, это ограничение v1. */
static void poll_df11(uint32_t now_ms)
{
  uint32_t dt_ms = now_ms - s_cache.df11_t_ms;
  uint32_t wheel;
  float best = 0.0f;
  bool any = false;

  if (dt_ms == 0U)
  {
    return;
  }

  for (wheel = 0U; wheel < (uint32_t)PULSE_IF_WHEEL_COUNT; wheel++)
  {
    float freq = df11_pulses_to_freq(pulse_if_take((pulse_if_wheel_t)wheel),
                                     dt_ms);
    float speed;

    if (df11_check_freq(freq) != DF11_OK)
    {
      continue;
    }

    speed = df11_freq_to_speed(freq);

    if ((!any) || (speed > best))
    {
      best = speed;
      any = true;
    }
  }

  s_cache.df11_t_ms = now_ms;
  s_cache.speed_mps = best;
  s_cache.speed_valid = any && pulse_if_ok();
}

/* Собрать входы из накопленных отсчётов с проверкой свежести. */
static bool build_from_cache(chain_input_t *out, uint32_t now_ms)
{
  memset(out, 0, sizeof(*out));
  out->t_ms = now_ms;

  if (s_cache.lws_seen
      && ((uint32_t)(now_ms - s_cache.lws_t_ms) <= APP_INPUT_TIMEOUT_MS))
  {
    out->delta_wheel_rad = s_cache.delta_rad;
    out->delta_valid = true;
  }

  if (s_cache.smi_seen
      && ((uint32_t)(now_ms - s_cache.smi_t_ms) <= APP_INPUT_TIMEOUT_MS))
  {
    out->yaw_rate_meas_rad_s = s_cache.yaw_rad_s;
    out->yaw_valid = true;
  }

  /* DF11: скорость посчитана из импульсов в poll_df11() на этом же шаге. */
  out->speed_mps = s_cache.speed_mps;
  out->speed_valid = s_cache.speed_valid;

  return out->delta_valid || out->yaw_valid || out->speed_valid;
}

#endif /* !OA_DATA_SOURCE_CSV */

#if defined(OA_DATA_SOURCE_CSV)

/* Следующая строка профиля: одна строка на шаг 10 мс. */
static bool poll_profile(chain_input_t *out)
{
  const oa_profile_row_t *row;

  if (s_profile_index >= oa_profile_row_count)
  {
    memset(out, 0, sizeof(*out));
    out->t_ms = time_if_now_ms();
    return false;   /* профиль кончился - данных больше нет */
  }

  row = &oa_profile_rows[s_profile_index];
  s_profile_index++;

  memset(out, 0, sizeof(*out));
  out->t_ms = row->t_ms;
  out->delta_wheel_rad = row->steer_rad;
  out->speed_mps = row->speed_mps;
  out->yaw_rate_meas_rad_s = row->yaw_rad_s;
  out->delta_valid = true;
  out->speed_valid = true;
  out->yaw_valid = true;

  return true;
}

#endif /* OA_DATA_SOURCE_CSV */

bool app_input_poll(chain_input_t *out)
{
  if (out == NULL)
  {
    return false;
  }

  /* Тестовый хук: подставленные входы действуют один шаг. */
  if (s_inject_pending)
  {
    *out = s_injected;
    s_inject_pending = false;
    return chain_input_valid(out);
  }

#if defined(OA_DATA_SOURCE_CSV)
  return poll_profile(out);
#else
  uint32_t now_ms = time_if_now_ms();

  poll_lws(now_ms);
  poll_smi700(now_ms);
  poll_df11(now_ms);

  return build_from_cache(out, now_ms);
#endif
}
