/**
  ******************************************************************************
  * @file    test_s2_pipeline.c
  * @brief   Сквозной тест каркаса прошивки (этап S2, уровень L2).
  ******************************************************************************
  * Проверяется вся цепочка на виртуальном времени:
  *   шаг 10 мс -> app_poll() -> app_step() -> журнал и LED;
  *   приём/передача CAN, обмен SPI, кнопка, сторож.
  * Реальное время не используется: 1 секунда "проходит" за 100 вызовов.
  *
  * Критерии приёмки S2:
  *   ровно 100 шагов и суммарное время 1,000 с.
  ******************************************************************************
  */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "bsp_gpio.h"
#include "bsp_iwdg.h"
#include "bsp_sim_hooks.h"
#include "can_iface.h"
#include "spi_iface.h"
#include "time_iface.h"
#include "uart_iface.h"

static int g_failures;

static void check(bool condition, const char *what)
{
  if (!condition)
  {
    printf("FAIL: %s\n", what);
    g_failures++;
  }
}

int main(void)
{
  static char text[16384];
  can_if_frame_t frame;
  can_if_frame_t stored;
  const uint8_t spi_tx[3] = {0x01, 0xA5, 0x5A};
  const uint8_t spi_reply[2] = {0x3C, 0xC3};
  uint8_t spi_rx[3] = {0};
  uint8_t spi_seen[3] = {0};
  uint16_t spi_seen_len;
  uint32_t spi_cs_before;
  uint32_t i;

  iwdg_sim_reset();
  app_init();

  /* Стартовая строка журнала: все интерфейсы поднялись. */
  uart_sim_text(UART_IF_LOG, text, sizeof(text));
  printf("старт: %s", (text[0] != '\0') ? text : "(журнал пуст)\n");
  check(strstr(text, "IF uart=ok time=ok can=ok spi=ok gpio=ok") != NULL,
        "строка состояния интерфейсов");
  check(gpio_sim_led(BSP_LED_OK), "LED_OK включён после app_init");

  /* Половина секунды: 50 шагов по 10 мс. */
  for (i = 0U; i < 50U; i++)
  {
    time_sim_advance_ms(TIME_IF_STEP_MS);
    app_poll();
  }

  check(app_step_count() == 50U, "после 0,5 с выполнено 50 шагов");
  check(time_if_now_ms() == 500U, "виртуальное время 500 мс");
  check(!gpio_sim_led(BSP_LED_OK), "LED_OK переключился на 0,5 с");

  /* Ещё половина секунды: ровно 1,000 с и 100 шагов. */
  for (i = 0U; i < 50U; i++)
  {
    time_sim_advance_ms(TIME_IF_STEP_MS);
    app_poll();
  }

  check(app_step_count() == 100U, "шагов ровно 100");
  check(app_second_count() == 1U, "целых секунд 1");
  check(time_if_now_ms() == 1000U, "суммарное время 1000 мс");
  check(gpio_sim_led(BSP_LED_OK), "LED_OK включён на 1,0 с");

  uart_sim_text(UART_IF_LOG, text, sizeof(text));
  check(strstr(text, "CYC 1 t=1000 ms") != NULL, "строка CYC 1 t=1000 ms");

  /* --- CAN: кадр из "шины" ------------------------------------------------ */
  memset(&frame, 0, sizeof(frame));
  frame.id = 0x180U;
  frame.dlc = CAN_IF_MAX_DLC;
  frame.data[0] = 0x11U;
  frame.data[1] = 0x22U;
  frame.data[2] = 0x33U;
  frame.data[3] = 0x44U;
  frame.data[7] = 0x88U;

  check(can_sim_inject(&frame), "кадр подставлен в приём");
  memset(&stored, 0, sizeof(stored));
  check(can_if_receive(&stored), "кадр принят интерфейсом");
  check(stored.id == 0x180U, "идентификатор принятого кадра");
  check(stored.dlc == CAN_IF_MAX_DLC, "длина принятого кадра");
  check(stored.data[3] == 0x44U, "данные принятого кадра");
  check(stored.t_ms == 1000U, "время приёма 1000 мс");
  check(!can_if_receive(&stored), "очередь приёма пуста");

  /* --- CAN: передача ------------------------------------------------------ */
  memset(&frame, 0, sizeof(frame));
  frame.id = 0x7DFU;
  frame.dlc = 2U;
  frame.data[0] = 0x01U;
  frame.data[1] = 0x02U;

  check(can_if_send(&frame), "кадр поставлен в передачу");
  check(can_sim_sent_count() == 1U, "отправлен один кадр");

  memset(&stored, 0, sizeof(stored));
  check(can_sim_sent(0U, &stored), "переданный кадр сохранён");
  check(stored.id == 0x7DFU, "идентификатор переданного кадра");
  check(stored.dlc == 2U, "длина переданного кадра");
  check(stored.t_ms == 1000U, "время передачи 1000 мс");

  /* --- SPI ---------------------------------------------------------------- */
  /* Приложение опрашивает SMI700 каждый шаг, поэтому считаем прирост CS
   * относительно состояния до собственного обмена теста. */
  spi_cs_before = spi_sim_cs_activations();

  spi_sim_set_response(spi_reply, (uint16_t)sizeof(spi_reply));
  spi_if_cs(true);
  check(spi_if_transfer(spi_tx, spi_rx, (uint16_t)sizeof(spi_tx)), "обмен SPI выполнен");
  spi_if_cs(false);

  check(spi_rx[0] == 0x3CU, "первый байт ответа SPI");
  check(spi_rx[1] == 0xC3U, "второй байт ответа SPI");

  spi_seen_len = spi_sim_last_tx(spi_seen, (uint16_t)sizeof(spi_seen));
  check(spi_seen_len == 3U, "записаны три переданных байта");
  check(spi_seen[1] == 0xA5U, "переданные байты совпадают");
  check(spi_sim_cs_activations() == (spi_cs_before + 1U),
        "CS активирован один раз тестом");

  /* --- Кнопка и сторож ----------------------------------------------------- */
  gpio_sim_set_button(true);
  check(bsp_gpio_button_pressed(), "кнопка читается как нажатая");

  check(iwdg_sim_kick_count() == 0U, "до запуска сторожа кормлений нет");
  bsp_iwdg_start();
  bsp_iwdg_kick();
  check(iwdg_sim_started(), "сторож запущен");
  check(iwdg_sim_kick_count() == 1U, "кормление сторожа учтено");

  printf("steps=%lu time=%lu ms seconds=%lu led_ok=%u can_sent=%lu spi_cs=%lu kicks=%lu\n",
         (unsigned long)app_step_count(),
         (unsigned long)time_if_now_ms(),
         (unsigned long)app_second_count(),
         (unsigned)(gpio_sim_led(BSP_LED_OK) ? 1U : 0U),
         (unsigned long)can_sim_sent_count(),
         (unsigned long)spi_sim_cs_activations(),
         (unsigned long)iwdg_sim_kick_count());

  if (g_failures != 0)
  {
    printf("провалов: %d\n", g_failures);
    return 1;
  }

  printf("s2 pipeline ok\n");
  return 0;
}
