/**
  ******************************************************************************
  * @file    bsp_spi_hal.c
  * @brief   SPI1 для датчика SMI700 на STM32F407 (этап S2).
  ******************************************************************************
  * Режим master, 8 бит, CPOL=0/CPHA=0, MSB first, 5,25 МГц (APB2 84 МГц / 16).
  * Выводы SCK/MISO/MOSI (PA5/PA6/PA7, AF5) настраиваются в MSP, выбор
  * устройства (PA4) - программный: низкий уровень активен.
  *
  * Скорость и режим SPI уточняются по datasheet SMI700,
  * поэтому параметры собраны в одном месте.
  ******************************************************************************
  */

#include "main.h"

#include "spi_iface.h"

/* Таймаут одного обмена, мс. */
#define SPI_TRANSFER_TIMEOUT_MS   10U

SPI_HandleTypeDef hspi1;

static bool s_ready;

void spi_if_init(void)
{
  GPIO_InitTypeDef gpio = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();

  /* CS: неактивное состояние - высокий уровень, выход push-pull. */
  HAL_GPIO_WritePin(SPI_CS_GPIO_Port, SPI_CS_Pin, GPIO_PIN_SET);

  gpio.Pin = SPI_CS_Pin;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(SPI_CS_GPIO_Port, &gpio);

  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 10U;

  s_ready = (HAL_SPI_Init(&hspi1) == HAL_OK);
}

bool spi_if_ok(void)
{
  return s_ready;
}

void spi_if_cs(bool active)
{
  HAL_GPIO_WritePin(SPI_CS_GPIO_Port, SPI_CS_Pin,
                    (active != false) ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

bool spi_if_transfer(const uint8_t *tx, uint8_t *rx, uint16_t len)
{
  uint8_t dummy_tx[SPI_IF_MAX_LEN] = {0};
  uint8_t dummy_rx[SPI_IF_MAX_LEN];
  const uint8_t *tx_ptr = tx;
  uint8_t *rx_ptr = rx;

  if (!s_ready || (len == 0U) || (len > SPI_IF_MAX_LEN))
  {
    return false;
  }

  /* HAL требует непустые буферы: подставляем нули/мусорный приёмник. */
  if (tx_ptr == NULL)
  {
    tx_ptr = dummy_tx;
  }

  if (rx_ptr == NULL)
  {
    rx_ptr = dummy_rx;
  }

  return (HAL_SPI_TransmitReceive(&hspi1, (uint8_t *)tx_ptr, rx_ptr, len,
                                  SPI_TRANSFER_TIMEOUT_MS) == HAL_OK);
}
