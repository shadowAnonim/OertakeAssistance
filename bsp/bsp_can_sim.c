/**
  ******************************************************************************
  * @file    bsp_can_sim.c
  * @brief   Подменный CAN для хостовых тестов (этап S2, уровень L2).
  ******************************************************************************
  * Две очереди:
  *   приём  - тест кладёт кадры через can_sim_inject(), прошивка забирает
  *            их через can_if_receive();
  *   передача - всё, что ушло в can_if_send(), сохраняется и проверяется
  *            через can_sim_sent_count()/can_sim_sent().
  * Отметка времени кадра всегда берётся из виртуального времени.
  ******************************************************************************
  */

#include <string.h>

#include "can_iface.h"
#include "time_iface.h"

#include "bsp_sim_hooks.h"

#define CAN_SIM_RING_LEN   16U

static can_if_frame_t s_in[CAN_SIM_RING_LEN];
static uint32_t       s_in_head;
static uint32_t       s_in_tail;
static uint32_t       s_in_lost;

static can_if_frame_t s_out[CAN_SIM_RING_LEN];
static uint32_t       s_out_head;
static uint32_t       s_out_tail;

static bool           s_ok;

void can_if_init(void)
{
  can_sim_reset();
  s_ok = true;
}

bool can_if_ok(void)
{
  return s_ok;
}

bool can_if_send(const can_if_frame_t *frame)
{
  uint32_t next;

  if ((frame == NULL) || (frame->dlc > CAN_IF_MAX_DLC))
  {
    return false;
  }

  next = (s_out_head + 1U) % CAN_SIM_RING_LEN;

  if (next == s_out_tail)
  {
    return false;   /* очередь передачи занята */
  }

  s_out[s_out_head] = *frame;
  s_out[s_out_head].t_ms = time_if_now_ms();
  s_out_head = next;

  return true;
}

bool can_if_receive(can_if_frame_t *frame)
{
  if ((frame == NULL) || (s_in_tail == s_in_head))
  {
    return false;
  }

  *frame = s_in[s_in_tail];
  s_in_tail = (s_in_tail + 1U) % CAN_SIM_RING_LEN;

  return true;
}

uint32_t can_if_lost_count(void)
{
  return s_in_lost;
}

void can_sim_reset(void)
{
  memset(s_in, 0, sizeof(s_in));
  memset(s_out, 0, sizeof(s_out));
  s_in_head = 0U;
  s_in_tail = 0U;
  s_in_lost = 0U;
  s_out_head = 0U;
  s_out_tail = 0U;
}

bool can_sim_inject(const can_if_frame_t *frame)
{
  uint32_t next;

  if ((frame == NULL) || (frame->dlc > CAN_IF_MAX_DLC))
  {
    return false;
  }

  next = (s_in_head + 1U) % CAN_SIM_RING_LEN;

  if (next == s_in_tail)
  {
    s_in_lost++;
    return false;
  }

  s_in[s_in_head] = *frame;
  s_in[s_in_head].t_ms = time_if_now_ms();
  s_in_head = next;

  return true;
}

uint32_t can_sim_sent_count(void)
{
  return (s_out_head + CAN_SIM_RING_LEN - s_out_tail) % CAN_SIM_RING_LEN;
}

bool can_sim_sent(uint32_t index, can_if_frame_t *out)
{
  uint32_t position;

  if ((out == NULL) || (index >= can_sim_sent_count()))
  {
    return false;
  }

  position = (s_out_tail + index) % CAN_SIM_RING_LEN;
  *out = s_out[position];

  return true;
}
