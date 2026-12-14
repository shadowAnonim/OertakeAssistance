/**
  ******************************************************************************
  * @file    app_automaton.h
  * @brief   Автомат сценария: ожидание, сопровождение, затухание, отказ (S6).
  ******************************************************************************
  * Состояния по плану S6 и ТЗ §4.2:
  *
  *   INIT -> MONITORING -> TRACKING -> SETTLING -> MONITORING -> ...
  *                \____________ FAULT ____________/
  *
  * Переходы:
  *   MONITORING -> TRACKING  : |δ| >= 0,037 рад (решение принимает chain.c);
  *   TRACKING   -> SETTLING  : |δ| <= 0,030 рад (гистерезис там же);
  *   SETTLING   -> MONITORING: через 2 с контроля затухания (200 шагов);
  *   SETTLING   -> TRACKING  : манёвр возобновился раньше, чем истекли 2 с;
  *   любое      -> FAULT     : 0,5 с без достоверных данных подряд;
  *   FAULT      -> MONITORING/TRACKING: данные вернулись.
  *
  * Модуль не включает HAL, не пишет в UART и не трогает датчики: его можно
  * прогонять на хосте по одной строке профиля (L1/L2).
  ******************************************************************************
  */
#ifndef APP_AUTOMATON_H
#define APP_AUTOMATON_H

#include <stdint.h>

#include "chain.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
  APP_STATE_INIT = 0,   /* первые шаги после включения             */
  APP_STATE_MONITORING, /* ожидание: руль почти прямой             */
  APP_STATE_TRACKING,   /* сопровождение: считаются r_эт, e, ПИД   */
  APP_STATE_SETTLING,   /* контроль затухания после манёвра, 2 с   */
  APP_STATE_FAULT       /* нет достоверных данных: рекомендаций нет */
} app_state_t;

/* Длительности в шагах по 10 мс (см. шапку файла). */
#define APP_INIT_STEPS          1U    /* INIT длится один такт           */
#define APP_SETTLING_STEPS    200U    /* 2,0 с затухания                 */
#define APP_FAULT_HOLD_STEPS   50U    /* 0,5 с без данных -> FAULT       */

typedef struct
{
  app_state_t   state;        /* текущее состояние                       */
  chain_state_t chain;        /* конвейер: режим, ПИД, результат шага    */
  uint32_t      state_steps;  /* шагов в текущем состоянии               */
  uint32_t      bad_steps;    /* подряд шагов без достоверных данных     */
  uint32_t      transitions;  /* всего смен состояния (для тестов)       */
} app_automaton_t;

/* Начальное состояние: INIT, конвейер в ожидании. */
void app_automaton_init(app_automaton_t *automaton);

/* Один шаг 10 мс: вызов конвейера и переход автомата. */
void app_automaton_step(app_automaton_t *automaton, const chain_input_t *in);

/* Имя состояния для лога: INIT/MONITOR/TRACK/SETTLE/FAULT. */
const char *app_state_name(app_state_t state);

#ifdef __cplusplus
}
#endif

#endif /* APP_AUTOMATON_H */
