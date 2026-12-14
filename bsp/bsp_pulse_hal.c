/**
  ******************************************************************************
  * @file    bsp_pulse_hal.c
  * @brief   Счётчики импульсов DF11 на STM32F407 (этап S8).
  ******************************************************************************
  * Четыре датчика DF11 (FL, FR, RL, RR) на PA0..PA3, прерывание по фронту
  * EXTI0..EXTI3. Каждый фронт увеличивает счётчик своего канала; главный
  * цикл забирает и обнуляет счётчики через pulse_if_take() раз в шаг 10 мс.
  *
  * Почему EXTI, а не TIM2_CH1..CH4: у одного таймера только один вход
  * внешнего тактирования, а захват четырёх каналов требует обработки
  * сравнений в прерывании. Для v1 (до 5 кГц на канал, 4 канала - до 20 тыс.
  * прерываний в секунду) EXTI проще и полностью проверяем на хосте.
  *
  * Уровни: DF11 - open collector 12 В, на плату приходит через согласующий
  * каскад (делитель + стабилитрон + 74HC14), поэтому вход 3,3 В с подтяжкой
  * вверх. Назначение выводов - см. interfaces/pulse_iface.h.
  ******************************************************************************
  */

#include "main.h"

#include "pulse_iface.h"

/* Выводы датчиков DF11: PA0..PA3. Номер вывода совпадает с номером канала. */
#define PULSE_GPIO_PINS   (GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3)

/* Счётчики импульсов: пишутся в HAL_GPIO_EXTI_Callback, читаются в цикле. */
static volatile uint32_t s_pulses[PULSE_IF_WHEEL_COUNT];
static bool s_ok;

void pulse_if_init(void)
{
  GPIO_InitTypeDef gpio = {0};
  uint32_t i;

  for (i = 0U; i < (uint32_t)PULSE_IF_WHEEL_COUNT; i++)
  {
    s_pulses[i] = 0U;
  }

  s_ok = false;

  __HAL_RCC_GPIOA_CLK_ENABLE();

  /* Вход с подтяжкой вверх, прерывание по нарастающему фронту. */
  gpio.Pin = PULSE_GPIO_PINS;
  gpio.Mode = GPIO_MODE_IT_RISING;
  gpio.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOA, &gpio);

  /* Ниже шага 10 мс (у TIM6 приоритет 5) и ниже CAN (6): счёт импульсов
   * не критичен к задержке обслуживания. */
  HAL_NVIC_SetPriority(EXTI0_IRQn, 7U, 0U);
  HAL_NVIC_SetPriority(EXTI1_IRQn, 7U, 0U);
  HAL_NVIC_SetPriority(EXTI2_IRQn, 7U, 0U);
  HAL_NVIC_SetPriority(EXTI3_IRQn, 7U, 0U);
  HAL_NVIC_EnableIRQ(EXTI0_IRQn);
  HAL_NVIC_EnableIRQ(EXTI1_IRQn);
  HAL_NVIC_EnableIRQ(EXTI2_IRQn);
  HAL_NVIC_EnableIRQ(EXTI3_IRQn);

  s_ok = true;
}

bool pulse_if_ok(void)
{
  return s_ok;
}

uint32_t pulse_if_take(pulse_if_wheel_t wheel)
{
  uint32_t primask;
  uint32_t pulses;

  if ((uint32_t)wheel >= (uint32_t)PULSE_IF_WHEEL_COUNT)
  {
    return 0U;
  }

  /* Чтение и сброс - под запретом прерываний: иначе фронт между двумя
   * операциями потеряется. Секция короткая (несколько команд). */
  primask = __get_PRIMASK();
  __disable_irq();
  pulses = s_pulses[wheel];
  s_pulses[wheel] = 0U;
  __set_PRIMASK(primask);

  return pulses;
}

/**
  * @brief  Фронт на PA0..PA3: номер вывода равен номеру канала колеса.
  */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  uint32_t i;

  for (i = 0U; i < (uint32_t)PULSE_IF_WHEEL_COUNT; i++)
  {
    if (GPIO_Pin == (uint16_t)(1U << i))
    {
      s_pulses[i]++;
      return;
    }
  }
}
