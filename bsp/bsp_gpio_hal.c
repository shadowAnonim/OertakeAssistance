/**
  ******************************************************************************
  * @file    bsp_gpio_hal.c
  * @brief   Светодиоды и кнопка на STM32F407 (этап S2).
  ******************************************************************************
  * PD12 - LED_OK, PD13 - LED_WARN, PE2 - BTN_TEST (вход с подтяжкой вверх).
  ******************************************************************************
  */

#include "main.h"

#include "bsp_gpio.h"

static uint16_t led_pin(bsp_led_t led)
{
  return (led == BSP_LED_WARN) ? LED_WARN_Pin : LED_OK_Pin;
}

void bsp_gpio_init(void)
{
  GPIO_InitTypeDef gpio = {0};

  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE();

  /* Светодиоды: выходы push-pull, погашены. */
  HAL_GPIO_WritePin(GPIOD, LED_OK_Pin | LED_WARN_Pin, GPIO_PIN_RESET);

  gpio.Pin = LED_OK_Pin | LED_WARN_Pin;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOD, &gpio);

  /* Кнопка: вход с подтяжкой вверх, нажатие замыкает на землю. */
  gpio.Pin = BTN_TEST_Pin;
  gpio.Mode = GPIO_MODE_INPUT;
  gpio.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(BTN_TEST_GPIO_Port, &gpio);
}

void bsp_gpio_led_set(bsp_led_t led, bool on)
{
  HAL_GPIO_WritePin(GPIOD, led_pin(led), (on != false) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void bsp_gpio_led_toggle(bsp_led_t led)
{
  HAL_GPIO_TogglePin(GPIOD, led_pin(led));
}

bool bsp_gpio_button_pressed(void)
{
  return (HAL_GPIO_ReadPin(BTN_TEST_GPIO_Port, BTN_TEST_Pin) == GPIO_PIN_RESET);
}
