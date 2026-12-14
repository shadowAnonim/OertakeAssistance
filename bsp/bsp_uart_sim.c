/**
  ******************************************************************************
  * @file    bsp_uart_sim.c
  * @brief   Подменные UART-порты для хостовых тестов (этап S2, уровень L2).
  ******************************************************************************
  * Всё, что прошивка "печатает", складывается в буферы портов. Тест читает
  * их через uart_sim_text() и сверяет с ожидаемым текстом.
  ******************************************************************************
  */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "uart_iface.h"

#include "bsp_sim_hooks.h"

#define UART_SIM_BUF_LEN   16384U   /* журнал S6: 100 строк в секунду с запасом */
#define UART_SIM_FMT_LEN     160U   /* буфер одного uart_if_printf          */

static char     s_buf[UART_IF_PORT_COUNT][UART_SIM_BUF_LEN];
static uint32_t s_len[UART_IF_PORT_COUNT];
static uint32_t s_dropped[UART_IF_PORT_COUNT];

static bool port_ok(uart_if_port_t port)
{
  return ((uint32_t)port < (uint32_t)UART_IF_PORT_COUNT);
}

void uart_if_init(void)
{
  uart_sim_reset();
}

void uart_if_write(uart_if_port_t port, const void *data, uint32_t len)
{
  uint32_t free_len;
  uint32_t copy_len;

  if (!port_ok(port) || (data == NULL) || (len == 0U))
  {
    return;
  }

  free_len = UART_SIM_BUF_LEN - s_len[port];

  if (free_len == 0U)
  {
    s_dropped[port] += len;
    return;
  }

  copy_len = (len < free_len) ? len : free_len;

  memcpy(&s_buf[port][s_len[port]], data, copy_len);
  s_len[port] += copy_len;

  if (copy_len < len)
  {
    s_dropped[port] += (len - copy_len);
  }
}

void uart_if_puts(uart_if_port_t port, const char *text)
{
  if (text == NULL)
  {
    return;
  }

  uart_if_write(port, text, (uint32_t)strlen(text));
}

void uart_if_printf(uart_if_port_t port, const char *fmt, ...)
{
  char line[UART_SIM_FMT_LEN];
  va_list args;
  int written;

  if (fmt == NULL)
  {
    return;
  }

  va_start(args, fmt);
  written = vsnprintf(line, sizeof(line), fmt, args);
  va_end(args);

  if (written <= 0)
  {
    return;
  }

  if ((uint32_t)written >= sizeof(line))
  {
    written = (int)(sizeof(line) - 1U);   /* обрезано - так и зафиксируем */
  }

  uart_if_write(port, line, (uint32_t)written);
}

uint32_t uart_if_read(uart_if_port_t port, void *buf, uint32_t max_len)
{
  /* На хосте входящих байт нет: Nextion и приёмный UART подставляются тестом. */
  (void)port;
  (void)buf;
  (void)max_len;

  return 0U;
}

void uart_sim_reset(void)
{
  memset(s_buf, 0, sizeof(s_buf));
  memset(s_len, 0, sizeof(s_len));
  memset(s_dropped, 0, sizeof(s_dropped));
}

uint32_t uart_sim_text(uart_if_port_t port, char *buf, uint32_t max_len)
{
  uint32_t copy_len;

  if (!port_ok(port) || (buf == NULL) || (max_len == 0U))
  {
    return 0U;
  }

  copy_len = s_len[port];

  if (copy_len > (max_len - 1U))
  {
    copy_len = max_len - 1U;
  }

  memcpy(buf, s_buf[port], copy_len);
  buf[copy_len] = '\0';

  return copy_len;
}
