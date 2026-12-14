/**
  ******************************************************************************
  * @file    smi700.h
  * @brief   Разбор кадра SMI700 - угловая скорость рыскания (этап S3).
  ******************************************************************************
  * ВНИМАНИЕ: формат кадра PROVISIONAL. Публичный datasheet Bosch SMI700
  * недоступен (NDA), подтверждены только: наличие SPI, разрешение
  * 100 LSB/(°/с), диапазон ±300 °/с (по ТЗ). Рабочее допущение:
  *   байт 0 - статус: бит 0 OK, бит 1 насыщение;
  *   байты 1-2 - угловая скорость, int16 LSB first, 100 LSB/(°/с);
  *   байт 3 - CRC-8 (полином 0x07, начальное значение 0) по байтам 0-2.
  * При получении datasheet меняется только sensors/smi700.c.
  * Формат кадра предварительный (PROVISIONAL), см. sensors/smi700.c.
  *
  * Файл не включает HAL и собирается как на STM32, так и на хосте.
  ******************************************************************************
  */
#ifndef SMI700_H
#define SMI700_H

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
  SMI700_OK = 0,      /* кадр корректен, значение в диапазоне          */
  SMI700_ERR_NULL,    /* нулевой указатель                             */
  SMI700_ERR_LEN,     /* длина не равна SMI700_FRAME_LEN               */
  SMI700_ERR_CRC,     /* не сошлась контрольная сумма                  */
  SMI700_ERR_STATUS,  /* бит OK = 0                                    */
  SMI700_ERR_RANGE    /* значение вне ±SMI700_RANGE_DPS                */
} smi700_status_t;

typedef struct
{
  uint32_t t_ms;          /* время кадра, мс                       */
  float    yaw_rate_rad_s;/* угловая скорость рыскания, рад/с      */
  float    yaw_rate_deg_s;/* она же в °/с                          */
  bool     saturated;     /* бит SAT: датчик на пределе диапазона  */
  bool     ok;            /* бит OK статуса                        */
} smi700_sample_t;

#ifdef __cplusplus
extern "C" {
#endif

/* CRC-8, полином 0x07, начальное значение 0. */
uint8_t smi700_crc8(const uint8_t *data, uint16_t len);

/**
  * @brief  Разобрать кадр SMI700.
  * @param  frame Данные кадра (см. раскладку в заголовке файла).
  * @param  len   Длина данных.
  * @param  t_ms  Время приёма, мс.
  * @param  out   Результат разбора.
  * @return SMI700_OK или код ошибки.
  */
smi700_status_t smi700_parse(const uint8_t *frame, uint16_t len,
                             uint32_t t_ms, smi700_sample_t *out);

#ifdef __cplusplus
}
#endif

#endif /* SMI700_H */
