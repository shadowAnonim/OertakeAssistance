/**
  ******************************************************************************
  * @file    df11.h
  * @brief   Пересчёт импульсов DF11 в скорость колеса (этап S3).
  ******************************************************************************
  * Датчик DF11 выдаёт импульсы по зубьям задающего диска. Физика CONFIRMED
  * (Bosch Motorsport: дифференциальный двойной Hall, 12 В, open collector),
  * число зубьев диска и максимальная частота - PROVISIONAL параметры
  * (DF11_TEETH, DF11_MAX_FREQ_HZ в sensor_params.h).
  *
  *   f = pulses / dt;   ω_w = 2π·f / N;   v ≈ R_w·ω_w.
  *
  * Приближение верно без пробуксовки и блокировки колеса (ТЗ §4.1.3).
  * Файл не включает HAL и собирается как на STM32, так и на хосте.
  ******************************************************************************
  */
#ifndef DF11_H
#define DF11_H

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
  DF11_OK = 0,     /* частота в допустимых пределах      */
  DF11_ERR_FREQ,   /* частота отрицательна или > максимума */
  DF11_ERR_TEETH   /* число зубьев равно нулю             */
} df11_status_t;

#ifdef __cplusplus
extern "C" {
#endif

/* Частота импульсов по числу импульсов за интервал dt_ms (0 при dt_ms = 0). */
float df11_pulses_to_freq(uint32_t pulses, uint32_t dt_ms);

/* Угловая скорость колеса, рад/с, при DF11_TEETH зубьях. */
float df11_freq_to_omega(float freq_hz);

/* То же с явным числом зубьев (0 при teeth = 0). */
float df11_freq_to_omega_n(float freq_hz, uint16_t teeth);

/* Линейная скорость автомобиля, м/с: R_w·ω_w. */
float df11_freq_to_speed(float freq_hz);

/* Сразу импульсы -> скорость, м/с. */
float df11_pulses_to_speed(uint32_t pulses, uint32_t dt_ms);

/* Проверка правдоподобия частоты (0 <= f <= DF11_MAX_FREQ_HZ). */
df11_status_t df11_check_freq(float freq_hz);

#ifdef __cplusplus
}
#endif

#endif /* DF11_H */
