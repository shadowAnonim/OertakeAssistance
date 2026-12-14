/**
  ******************************************************************************
  * @file    can_iface.h
  * @brief   Интерфейс шины CAN (этап S2).
  ******************************************************************************
  * На цели - CAN1 (PB8/PB9, 500 кбит/с, фильтр "принимать всё" в FIFO0,
  * приём по прерыванию CAN1_RX0). На хосте - очереди с подстановкой кадров
  * из теста. Реализации: bsp/bsp_can_hal.c, bsp/bsp_can_sim.c.
  ******************************************************************************
  */
#ifndef CAN_IFACE_H
#define CAN_IFACE_H

#include <stdbool.h>
#include <stdint.h>

/* Классический CAN: максимум 8 байт данных в кадре. */
#define CAN_IF_MAX_DLC   8U

/* Кадр в терминах алгоритма: без аппаратных подробностей. */
typedef struct
{
  uint32_t id;                          /* 11-битный (STD) или 29-битный (EXT) идентификатор */
  uint32_t t_ms;                        /* время приёма/передачи, мс                        */
  uint8_t  dlc;                         /* длина данных, 0..8                              */
  uint8_t  data[CAN_IF_MAX_DLC];        /* данные                                          */
} can_if_frame_t;

#ifdef __cplusplus
extern "C" {
#endif

/* Настроить CAN1 и включить приём в FIFO0. */
void can_if_init(void);

/* Инициализация прошла успешно (на эмуляторе без шины может быть false). */
bool can_if_ok(void);

/* Поставить кадр в очередь передачи. false - очередь занята или CAN не готов. */
bool can_if_send(const can_if_frame_t *frame);

/* Забрать принятый кадр. false - очередь приёма пуста. */
bool can_if_receive(can_if_frame_t *frame);

/* Сколько входящих кадров потеряно из-за переполнения очереди (для S4). */
uint32_t can_if_lost_count(void);

#ifdef __cplusplus
}
#endif

#endif /* CAN_IFACE_H */
