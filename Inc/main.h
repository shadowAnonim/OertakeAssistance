
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

/* Версия прошивки: печатается в журнал при старте. */
#define FW_VERSION "0.2.0-s2"

/* Светодиоды на отладочной плате: PD12 - "годен", PD13 - "предупреждение". */
#define LED_OK_Pin           GPIO_PIN_12
#define LED_OK_GPIO_Port     GPIOD
#define LED_WARN_Pin         GPIO_PIN_13
#define LED_WARN_GPIO_Port   GPIOD

/* Сервисная кнопка BTN_TEST: PE2, вход с подтяжкой вверх (нажатие - низкий). */
#define BTN_TEST_Pin         GPIO_PIN_2
#define BTN_TEST_GPIO_Port   GPIOE

/* Выбор устройства SMI700 на SPI1: PA4, программное управление CS. */
#define SPI_CS_Pin           GPIO_PIN_4
#define SPI_CS_GPIO_Port     GPIOA

/* Отладочный UART: USART1, PA9 (TX) / PA10 (RX), 115200 8N1. */
#define DEBUG_UART_BAUDRATE  115200U

/* UART дисплея Nextion: USART3, PD8 (TX) / PD9 (RX), заводские 9600 8N1. */
#define UI_UART_BAUDRATE     9600U

/* Вызывается при неустранимой ошибке инициализации. */
void Error_Handler(void);

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
