/**
  ******************************************************************************
  * @file    bsp_spi_sim.c
  * @brief   Подменный SPI для хостовых тестов (этап S2, уровень L2).
  ******************************************************************************
  * Тест задаёт ответ устройства (spi_sim_set_response), прошивка обменивается
  * байтами через spi_if_transfer(), после чего тест проверяет отправленное
  * (spi_sim_last_tx) и число активаций CS (spi_sim_cs_activations).
  ******************************************************************************
  */

#include <string.h>

#include "spi_iface.h"

#include "bsp_sim_hooks.h"

static uint8_t  s_response[SPI_IF_MAX_LEN];
static uint16_t s_response_len;

static uint8_t  s_last_tx[SPI_IF_MAX_LEN];
static uint16_t s_last_tx_len;

static uint32_t s_cs_activations;
static bool     s_cs_active;
static bool     s_ok;

void spi_if_init(void)
{
  spi_sim_reset();
  s_ok = true;
}

bool spi_if_ok(void)
{
  return s_ok;
}

void spi_if_cs(bool active)
{
  if (active && !s_cs_active)
  {
    s_cs_activations++;
  }

  s_cs_active = active;
}

bool spi_if_transfer(const uint8_t *tx, uint8_t *rx, uint16_t len)
{
  uint16_t i;

  if ((len == 0U) || (len > SPI_IF_MAX_LEN))
  {
    return false;
  }

  s_last_tx_len = len;

  for (i = 0U; i < len; i++)
  {
    s_last_tx[i] = (tx != NULL) ? tx[i] : 0U;

    if (rx != NULL)
    {
      rx[i] = (i < s_response_len) ? s_response[i] : 0xFFU;
    }
  }

  return true;
}

void spi_sim_reset(void)
{
  memset(s_response, 0, sizeof(s_response));
  memset(s_last_tx, 0, sizeof(s_last_tx));
  s_response_len = 0U;
  s_last_tx_len = 0U;
  s_cs_activations = 0U;
  s_cs_active = false;
}

void spi_sim_set_response(const uint8_t *data, uint16_t len)
{
  if ((data == NULL) || (len > SPI_IF_MAX_LEN))
  {
    s_response_len = 0U;
    return;
  }

  memcpy(s_response, data, len);
  s_response_len = len;
}

uint16_t spi_sim_last_tx(uint8_t *buf, uint16_t max_len)
{
  uint16_t copy_len = s_last_tx_len;

  if ((buf == NULL) || (max_len == 0U))
  {
    return 0U;
  }

  if (copy_len > max_len)
  {
    copy_len = max_len;
  }

  memcpy(buf, s_last_tx, copy_len);

  return copy_len;
}

uint32_t spi_sim_cs_activations(void)
{
  return s_cs_activations;
}
