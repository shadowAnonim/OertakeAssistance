/**
  ******************************************************************************
  * @file    bsp_uart_hal.c
  * @brief   Порты USART1 (журнал) и USART3 (Nextion) на STM32F407 (этап S2).
  ******************************************************************************
  * Выводы задаются в Src/stm32f4xx_hal_msp.c:
  *   USART1 - PA9/PA10, AF7, 115200 8N1;
  *   USART3 - PD8/PD9,  AF7, 9600 8N1 (заводская скорость Nextion).
  ******************************************************************************
  */

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "main.h"

#include "uart_iface.h"

/* Буфер одной форматированной строки. */
#define UART_FMT_BUF_LEN   160U

/* Таймаут одного байта при передаче, мс (при 115200 байт идёт ~0,09 мс). */
#define UART_TX_TIMEOUT_MS  10U

UART_HandleTypeDef huart1;   /* журнал  */
UART_HandleTypeDef huart3;   /* Nextion */

static uint8_t s_ready[UART_IF_PORT_COUNT];

static bool port_ok(uart_if_port_t port)
{
  return ((uint32_t)port < (uint32_t)UART_IF_PORT_COUNT);
}

static UART_HandleTypeDef *port_handle(uart_if_port_t port)
{
  return (port == UART_IF_UI) ? &huart3 : &huart1;
}

static bool uart_setup(UART_HandleTypeDef *huart, USART_TypeDef *instance, uint32_t baud)
{
  huart->Instance = instance;
  huart->Init.BaudRate = baud;
  huart->Init.WordLength = UART_WORDLENGTH_8B;
  huart->Init.StopBits = UART_STOPBITS_1;
  huart->Init.Parity = UART_PARITY_NONE;
  huart->Init.Mode = UART_MODE_TX_RX;
  huart->Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart->Init.OverSampling = UART_OVERSAMPLING_16;

  return (HAL_UART_Init(huart) == HAL_OK);
}

void uart_if_init(void)
{
  s_ready[UART_IF_LOG] = 0U;
  s_ready[UART_IF_UI] = 0U;

  /* Без журнала прошивка "немая": это неустранимая ошибка инициализации. */
  if (!uart_setup(&huart1, USART1, DEBUG_UART_BAUDRATE))
  {
    Error_Handler();
  }

  s_ready[UART_IF_LOG] = 1U;

  /* Дисплей необязателен: отказ USART3 не останавливает систему. */
  s_ready[UART_IF_UI] = uart_setup(&huart3, USART3, UI_UART_BAUDRATE) ? 1U : 0U;
}

void uart_if_write(uart_if_port_t port, const void *data, uint32_t len)
{
  uint32_t timeout_ms;

  if (!port_ok(port) || (s_ready[port] == 0U) || (data == NULL) || (len == 0U))
  {
    return;
  }

  timeout_ms = UART_TX_TIMEOUT_MS + (len * 2U);

  (void)HAL_UART_Transmit(port_handle(port), (uint8_t *)data, (uint16_t)len, timeout_ms);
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
  char line[UART_FMT_BUF_LEN];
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
    written = (int)(sizeof(line) - 1U);
  }

  uart_if_write(port, line, (uint32_t)written);
}

uint32_t uart_if_read(uart_if_port_t port, void *buf, uint32_t max_len)
{
  UART_HandleTypeDef *huart;
  uint8_t *out = (uint8_t *)buf;
  uint32_t count = 0U;

  if (!port_ok(port) || (s_ready[port] == 0U) || (buf == NULL) || (max_len == 0U))
  {
    return 0U;
  }

  huart = port_handle(port);

  while ((count < max_len) && (__HAL_UART_GET_FLAG(huart, UART_FLAG_RXNE) != RESET))
  {
    if (HAL_UART_Receive(huart, &out[count], 1U, 1U) != HAL_OK)
    {
      break;
    }

    count++;
  }

  return count;
}
