/**
  ******************************************************************************
  * @file    app.c
  * @brief   Приложение: шаг 10 мс, конвейер, автомат и журнал (S2-S6).
  ******************************************************************************
  * Файл не включает HAL и собирается как на STM32, так и на хосте.
  * Вся работа с железом - только через интерфейсы time/can/spi/uart и BSP.
  *
  * Один шаг 10 мс с этапа S6:
  *   app_input_poll()      - отсчёты датчиков (или строки профиля эмуляции);
  *   app_automaton_step()  - chain_step() и переход состояния;
  *   app_log_write()       - строка "A t=... st=... lv=..." в USART1.
  ******************************************************************************
  */

#include "app.h"

#include "app_input.h"
#include "app_log.h"
#include "bsp_gpio.h"
#include "bsp_iwdg.h"
#include "can_iface.h"
#include "pulse_iface.h"
#include "spi_iface.h"
#include "time_iface.h"
#include "uart_iface.h"

/* Периоды индикации, в шагах по 10 мс. */
#define APP_BLINK_STEPS     50U     /* 500 мс - мигание LED_OK        */
#define APP_SECOND_STEPS   100U     /* 1000 мс - строка журнала "CYC" */

static uint32_t s_steps;
static uint32_t s_seconds;
static app_automaton_t s_automaton;

void app_init(void)
{
  s_steps = 0U;
  s_seconds = 0U;

  /* Сначала журнал: если что-то ниже не поднимется, это будет видно. */
  uart_if_init();
  time_if_init();
  can_if_init();
  spi_if_init();
  pulse_if_init();
  bsp_gpio_init();

  app_input_init();
  app_automaton_init(&s_automaton);

  bsp_gpio_led_set(BSP_LED_WARN, false);
  bsp_gpio_led_set(BSP_LED_OK, true);

  uart_if_printf(UART_IF_LOG,
                 "IF uart=ok time=ok can=%s spi=%s gpio=ok pulse=%s src=%s\r\n",
                 can_if_ok() ? "ok" : "fail",
                 spi_if_ok() ? "ok" : "fail",
                 pulse_if_ok() ? "ok" : "fail",
                 app_input_emu_active() ? "csv" : "sensors");

  /* Первая строка лога: состояние INIT при t = 0. */
  app_log_write(0U, &s_automaton.chain.out, app_state_name(s_automaton.state));
}

void app_poll(void)
{
  /* На цели шаги копит TIM6, на хосте - тест через time_sim_advance_ms(). */
  while (time_if_take_tick())
  {
    chain_input_t input;

    s_steps++;

    bsp_iwdg_kick();

    /* Данные шага: датчики, профиль эмуляции или подстановка теста. */
    (void)app_input_poll(&input);

    app_automaton_step(&s_automaton, &input);

    /* Журнал алгоритма: одна строка на шаг - по нему проверяются L2/L3. */
    app_log_write(time_if_now_ms(), &s_automaton.chain.out,
                  app_state_name(s_automaton.state));

    if ((s_steps % APP_BLINK_STEPS) == 0U)
    {
      bsp_gpio_led_toggle(BSP_LED_OK);
    }

    if ((s_steps % APP_SECOND_STEPS) == 0U)
    {
      s_seconds++;
      uart_if_printf(UART_IF_LOG, "CYC %lu t=%lu ms\r\n",
                     (unsigned long)s_seconds,
                     (unsigned long)time_if_now_ms());
    }
  }
}

uint32_t app_step_count(void)
{
  return s_steps;
}

uint32_t app_second_count(void)
{
  return s_seconds;
}

app_state_t app_state(void)
{
  return s_automaton.state;
}

const chain_output_t *app_chain_output(void)
{
  return &s_automaton.chain.out;
}

uint32_t app_transition_count(void)
{
  return s_automaton.transitions;
}

