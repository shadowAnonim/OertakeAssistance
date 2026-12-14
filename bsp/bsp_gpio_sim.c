/**
  ******************************************************************************
  * @file    bsp_gpio_sim.c
  * @brief   Подменные светодиоды и кнопка для хостовых тестов (этап S2).
  ******************************************************************************
  */

#include "bsp_gpio.h"

#include "bsp_sim_hooks.h"

static bool s_led[BSP_LED_COUNT];
static bool s_button_pressed;

void bsp_gpio_init(void)
{
  gpio_sim_reset();
}

void bsp_gpio_led_set(bsp_led_t led, bool on)
{
  if ((uint32_t)led < (uint32_t)BSP_LED_COUNT)
  {
    s_led[led] = on;
  }
}

void bsp_gpio_led_toggle(bsp_led_t led)
{
  if ((uint32_t)led < (uint32_t)BSP_LED_COUNT)
  {
    s_led[led] = !s_led[led];
  }
}

bool bsp_gpio_button_pressed(void)
{
  return s_button_pressed;
}

void gpio_sim_reset(void)
{
  uint32_t i;

  for (i = 0U; i < (uint32_t)BSP_LED_COUNT; i++)
  {
    s_led[i] = false;
  }

  s_button_pressed = false;
}

bool gpio_sim_led(bsp_led_t led)
{
  if ((uint32_t)led >= (uint32_t)BSP_LED_COUNT)
  {
    return false;
  }

  return s_led[led];
}

void gpio_sim_set_button(bool pressed)
{
  s_button_pressed = pressed;
}
