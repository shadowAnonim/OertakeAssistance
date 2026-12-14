/**
  ******************************************************************************
  * @file    app_log.h
  * @brief   Строка журнала алгоритма в USART1 (этап S6).
  ******************************************************************************
  * Формат одной строки - ключ=значение, без пробелов внутри значений, чтобы
  * её можно было разобрать и глазами, и скриптом (приёмка S6):
  *
  *   A t=7230 d=2.100 rref=0.760 rmeas=0.740 e=0.020 u=1.769 st=TRACK lv=NONE
  *
  *   t    - время шага, мс;
  *   d    - угол рулевого колеса, °;
  *   rref - r_эт (эталон), °/с;
  *   rmeas- r_изм (датчик), °/с;
  *   e    - ошибка e = r_эт − r_изм, °/с;
  *   u    - выход ПИД, °;
  *   st   - состояние автомата (INIT/MONITOR/TRACK/SETTLE/FAULT);
  *   lv   - уровень предупреждения (NONE/WARN/DANGER).
  *
  * Внутри проекта единицы - СИ; в градусы пересчитывается только здесь,
  * на границе с человеком.
  ******************************************************************************
  */
#ifndef APP_LOG_H
#define APP_LOG_H

#include <stdint.h>

#include "chain.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
  * @brief  Сформировать строку журнала без записи в порт.
  * @param  buf        Буфер результата (всегда завершается нулём).
  * @param  size       Размер буфера, байт (> 0).
  * @param  t_ms       Время шага, мс.
  * @param  out        Результат конвейера; NULL - нулевые значения.
  * @param  state_name Имя состояния автомата.
  * @return Число записанных символов без завершающего нуля.
  */
int app_log_format(char *buf, uint32_t size, uint32_t t_ms,
                   const chain_output_t *out, const char *state_name);

/* То же, сразу в журнал USART1 (UART_IF_LOG). */
void app_log_write(uint32_t t_ms, const chain_output_t *out,
                   const char *state_name);

#ifdef __cplusplus
}
#endif

#endif /* APP_LOG_H */
