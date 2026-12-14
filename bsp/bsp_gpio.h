/**
  ******************************************************************************
  * @file    bsp_gpio.h
  * @brief   Светодиоды и сервисная кнопка платы (этап S2).
  ******************************************************************************
  * LED_OK   - PD12 (в Renode - UserLED), LED_WARN - PD13.
  * BTN_TEST - PE2, вход с подтяжкой вверх, нажатие = низкий уровень.
  * Реализации: bsp/bsp_gpio_hal.c (цель), bsp/bsp_gpio_sim.c (хост).
  ******************************************************************************
  */
#ifndef BSP_GPIO_H
#define BSP_GPIO_H

#include <stdbool.h>

/* Светодиоды индикации. */
typedef enum
{
  BSP_LED_OK = 0,           /* "годен"          */
  BSP_LED_WARN = 1,         /* "предупреждение" */
  BSP_LED_COUNT
} bsp_led_t;

#ifdef __cplusplus
extern "C" {
#endif

void bsp_gpio_init(void);

void bsp_gpio_led_set(bsp_led_t led, bool on);

void bsp_gpio_led_toggle(bsp_led_t led);

/* true - кнопка нажата (учитывается активный низкий уровень). */
bool bsp_gpio_button_pressed(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_GPIO_H */
