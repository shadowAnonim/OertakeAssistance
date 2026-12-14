/**
  ******************************************************************************
  * @file    uart_iface.h
  * @brief   Интерфейс последовательных портов (этап S2).
  ******************************************************************************
  * Два независимых канала:
  *   UART_IF_LOG - USART1, PA9/PA10, отладочный журнал на ПК;
  *   UART_IF_UI  - USART3, PD8/PD9, дисплей Nextion (через level shifter).
  * Реализации: bsp/bsp_uart_hal.c (цель), bsp/bsp_uart_sim.c (хост).
  ******************************************************************************
  */
#ifndef UART_IFACE_H
#define UART_IFACE_H

#include <stdint.h>

/* Каналы. Значения фиксированы: на них опираются тесты и отчёты. */
typedef enum
{
  UART_IF_LOG = 0,          /* журнал (USART1)                       */
  UART_IF_UI  = 1,          /* Nextion  (USART3)                     */
  UART_IF_PORT_COUNT
} uart_if_port_t;

#ifdef __cplusplus
extern "C" {
#endif

/* Инициализация портов и выводов. */
void uart_if_init(void);

/* Записать байты в порт (блокирующе, с ограничением по времени). */
void uart_if_write(uart_if_port_t port, const void *data, uint32_t len);

/* Записать строку без завершающего нуля. */
void uart_if_puts(uart_if_port_t port, const char *text);

/* Форматированный вывод (как printf) в выбранный порт. */
#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void uart_if_printf(uart_if_port_t port, const char *fmt, ...);

/**
  * @brief  Прочитать принятые байты без ожидания.
  * @return Число прочитанных байт (0 - данных нет).
  */
uint32_t uart_if_read(uart_if_port_t port, void *buf, uint32_t max_len);

#ifdef __cplusplus
}
#endif

#endif /* UART_IFACE_H */
