/**
  ******************************************************************************
  * @file    pulse_iface.h
  * @brief   Интерфейс счётчиков импульсов датчиков скорости колёс DF11 (S8).
  ******************************************************************************
  * Четыре колеса: FL, FR, RL, RR. На цели - выводы PA0..PA3 (EXTI0..EXTI3):
  * каждый фронт DF11 увеличивает счётчик своего канала. Главный цикл раз
  * в шаг 10 мс забирает накопленное через pulse_if_take(), счётчик при этом
  * обнуляется. На хосте - подменная реализация с подстановкой импульсов
  * из теста (bsp_sim_hooks.h: pulse_sim_add).
  * Реализации: bsp/bsp_pulse_hal.c (цель), bsp/bsp_pulse_sim.c (хост).
  * Файл не включает HAL и собирается как на STM32, так и на хосте.
  ******************************************************************************
  */
#ifndef PULSE_IFACE_H
#define PULSE_IFACE_H

#include <stdbool.h>
#include <stdint.h>

/* Колесо и его вывод на цели (PA0..PA3). */
typedef enum
{
  PULSE_IF_WHEEL_FL = 0,   /* переднее левое  - PA0, EXTI0 */
  PULSE_IF_WHEEL_FR = 1,   /* переднее правое - PA1, EXTI1 */
  PULSE_IF_WHEEL_RL = 2,   /* заднее левое    - PA2, EXTI2 */
  PULSE_IF_WHEEL_RR = 3,   /* заднее правое   - PA3, EXTI3 */
  PULSE_IF_WHEEL_COUNT
} pulse_if_wheel_t;

#ifdef __cplusplus
extern "C" {
#endif

/* Настроить выводы датчиков и прерывания по фронту. */
void pulse_if_init(void);

/* Счётчики настроены. */
bool pulse_if_ok(void);

/**
  * @brief  Число импульсов канала с предыдущего вызова.
  * @param  wheel Канал колеса.
  * @return Импульсы, накопленные с прошлого вызова; счётчик обнуляется.
  *         Неверный канал - 0.
  */
uint32_t pulse_if_take(pulse_if_wheel_t wheel);

#ifdef __cplusplus
}
#endif

#endif /* PULSE_IFACE_H */
