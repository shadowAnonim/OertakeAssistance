/**
  ******************************************************************************
  * @file    lws_can.h
  * @brief   Разбор кадров LWS - угол рулевого колеса (этап S3).
  ******************************************************************************
  * Протокол CONFIRMED по datasheet Bosch Motorsport LWS:
  *   CAN 500 кбит/с, 100 Гц, ID 0x2B0, DLC 5, байты LSB first;
  *   байты 0-1 - угол (int16, 0,1°/бит), байт 2 - скорость (uint8, 4 °/с на бит),
  *   байт 3 - статус: бит 0 OK, бит 1 CAL, бит 2 TRIM.
  * CRC и счётчика в кадре нет: достоверность - по статусу и sentinel-значениям.
  * Источник: datasheet Bosch Motorsport LWS.
  *
  * Файл не включает HAL и собирается как на STM32, так и на хосте.
  ******************************************************************************
  */
#ifndef LWS_CAN_H
#define LWS_CAN_H

#include <stdbool.h>
#include <stdint.h>

/* Результат разбора кадра. */
typedef enum
{
  LWS_OK = 0,       /* кадр наш, угол достоверен                       */
  LWS_ERR_NULL,     /* нулевой указатель                               */
  LWS_ERR_ID,       /* идентификатор не 0x2B0                          */
  LWS_ERR_DLC,      /* длина кадра меньше 5                            */
  LWS_ERR_STATUS,   /* OK = 0: внутренняя неисправность датчика        */
  LWS_ERR_INVALID,  /* угол = 0x7FFF: сигнал недостоверен              */
  LWS_ERR_RANGE     /* угол вне диапазона ±780°                        */
} lws_status_t;

/* Один разобранный отсчёт датчика. */
typedef struct
{
  uint32_t t_ms;        /* время кадра, мс                            */
  float    angle_rad;   /* угол рулевого колеса, рад                  */
  float    angle_deg;   /* он же в градусах                           */
  float    speed_rad_s; /* угловая скорость руля, рад/с               */
  float    speed_deg_s; /* она же в °/с                               */
  bool     speed_valid; /* false: в кадре sentinel 0xFF               */
  bool     ok;          /* бит OK статуса                             */
  bool     calibrated;  /* бит CAL: датчик калиброван                 */
  bool     trimmed;     /* бит TRIM: датчик оттриммирован             */
} lws_sample_t;

#ifdef __cplusplus
extern "C" {
#endif

/**
  * @brief  Разобрать кадр 0x2B0.
  * @param  id    Идентификатор кадра (ожидается LWS_CAN_ID_STD).
  * @param  dlc   Длина данных.
  * @param  data  Данные кадра.
  * @param  t_ms  Время приёма, мс.
  * @param  out   Результат; при ошибке поля заполняются насколько возможно
  *               (статусные флаги), угол остаётся нулевым.
  * @return LWS_OK или код ошибки.
  */
lws_status_t lws_parse(uint32_t id, uint8_t dlc, const uint8_t *data,
                       uint32_t t_ms, lws_sample_t *out);

/**
  * @brief  Собрать кадр команды 0x7C0 с произвольным кодом CCW.
  * @param  ccw  Код команды (LWS_CCW_ZERO / LWS_CCW_RESET_CAL).
  * @param  data Буфер не меньше 8 байт.
  * @param  dlc  Длина собранного кадра (1).
  * @return true при успехе.
  */
bool lws_build_cmd(uint8_t ccw, uint8_t *data, uint8_t *dlc);

/* Обнулить угол: кадр 0x7C0, CCW = 0x03. */
bool lws_build_zero_cmd(uint8_t *data, uint8_t *dlc);

/* Сбросить калибровку: кадр 0x7C0, CCW = 0x05. */
bool lws_build_reset_cal_cmd(uint8_t *data, uint8_t *dlc);

#ifdef __cplusplus
}
#endif

#endif /* LWS_CAN_H */
