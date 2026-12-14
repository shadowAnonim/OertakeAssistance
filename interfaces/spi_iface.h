/**
  ******************************************************************************
  * @file    spi_iface.h
  * @brief   Интерфейс SPI (этап S2).
  ******************************************************************************
  * На цели - SPI1, режим master, 8 бит, CPOL=0/CPHA=0, PA5/PA6/PA7 (AF5),
  * выбор устройства - программный, PA4 (низкий уровень = активен).
  * SMI700 в Renode не моделируется, поэтому проверка протокола - уровни L1/L2.
  * Реализации: bsp/bsp_spi_hal.c, bsp/bsp_spi_sim.c.
  ******************************************************************************
  */
#ifndef SPI_IFACE_H
#define SPI_IFACE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Настроить SPI1 и вывод CS. */
void spi_if_init(void);

/* Инициализация прошла успешно. */
bool spi_if_ok(void);

/* Управление выбором устройства: true - активен (CS в низком уровне). */
void spi_if_cs(bool active);

/**
  * @brief  Одновременная передача и приём.
  * @param  tx  Передаваемые байты (NULL - передавать нули).
  * @param  rx  Принятые байты (NULL - не сохранять).
  * @param  len Число байт, 1..SPI_IF_MAX_LEN.
  * @return true при успехе.
  */
bool spi_if_transfer(const uint8_t *tx, uint8_t *rx, uint16_t len);

/* Максимальный размер одного обмена (ограничение для буферов тестов). */
#define SPI_IF_MAX_LEN   32U

#ifdef __cplusplus
}
#endif

#endif /* SPI_IFACE_H */
