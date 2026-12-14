/**
  ******************************************************************************
  * @file    bsp_can_hal.c
  * @brief   CAN1 для датчика LWS на STM32F407 (этап S2).
  ******************************************************************************
  * CAN1, PB9 (TX) / PB8 (RX), AF9, 500 кбит/с:
  *   APB1 42 МГц / 6 = 7 МГц, квант 1/7 МГц = 142,9 нс,
  *   (1 + BS1 11 + BS2 2) = 14 квантов = 2 мкс - 500 кбит/с.
  * Фильтр 0 в режиме маски принимает всё в FIFO0; приём - по прерыванию
  * CAN1_RX0, кадры складываются в кольцевую очередь и разбираются в главном
  * цикле. Переполнение очереди считается (can_if_lost_count) - это вход для
  * контроля достоверности на этапе S4.
  *
  * В эмуляторе шины нет: если HAL_CAN_Init не завершился, система продолжает
  * работать, а can_if_ok() возвращает false (строка IF в журнале).
  ******************************************************************************
  */

#include <string.h>

#include "main.h"

#include "can_iface.h"

#define CAN_RX_QUEUE_LEN        16U     /* кадров в очереди приёма */
#define CAN_IF_PRESCALER         6U     /* 42 МГц / 6 = 7 МГц      */

CAN_HandleTypeDef hcan1;

static can_if_frame_t s_rx_queue[CAN_RX_QUEUE_LEN];
static volatile uint32_t s_rx_head;
static volatile uint32_t s_rx_tail;
static volatile uint32_t s_rx_lost;
static bool s_ready;

void can_if_init(void)
{
  CAN_FilterTypeDef filter = {0};

  s_rx_head = 0U;
  s_rx_tail = 0U;
  s_rx_lost = 0U;
  s_ready = false;

  hcan1.Instance = CAN1;
  hcan1.Init.Prescaler = CAN_IF_PRESCALER;
  hcan1.Init.Mode = CAN_MODE_NORMAL;
  hcan1.Init.SyncJumpWidth = CAN_SJW_1TQ;
  hcan1.Init.TimeSeg1 = CAN_BS1_11TQ;
  hcan1.Init.TimeSeg2 = CAN_BS2_2TQ;
  hcan1.Init.TimeTriggeredMode = DISABLE;
  hcan1.Init.AutoBusOff = ENABLE;
  hcan1.Init.AutoWakeUp = DISABLE;
  hcan1.Init.AutoRetransmission = ENABLE;
  hcan1.Init.ReceiveFifoLocked = DISABLE;
  hcan1.Init.TransmitFifoPriority = DISABLE;

  if (HAL_CAN_Init(&hcan1) != HAL_OK)
  {
    return;
  }

  /* Фильтр 0: маска нулевая - пропускать любые идентификаторы в FIFO0. */
  filter.FilterBank = 0U;
  filter.FilterMode = CAN_FILTERMODE_IDMASK;
  filter.FilterScale = CAN_FILTERSCALE_32BIT;
  filter.FilterIdHigh = 0x0000U;
  filter.FilterIdLow = 0x0000U;
  filter.FilterMaskIdHigh = 0x0000U;
  filter.FilterMaskIdLow = 0x0000U;
  filter.FilterFIFOAssignment = CAN_RX_FIFO0;
  filter.FilterActivation = ENABLE;
  filter.SlaveStartFilterBank = 14U;

  if (HAL_CAN_ConfigFilter(&hcan1, &filter) != HAL_OK)
  {
    return;
  }

  if (HAL_CAN_Start(&hcan1) != HAL_OK)
  {
    return;
  }

  if (HAL_CAN_ActivateNotification(&hcan1, CAN_IT_RX_FIFO0_MSG_PENDING) != HAL_OK)
  {
    return;
  }

  s_ready = true;
}

bool can_if_ok(void)
{
  return s_ready;
}

bool can_if_send(const can_if_frame_t *frame)
{
  CAN_TxHeaderTypeDef header;
  uint8_t data[CAN_IF_MAX_DLC] = {0};
  uint32_t mailbox = 0U;

  if (!s_ready || (frame == NULL) || (frame->dlc > CAN_IF_MAX_DLC))
  {
    return false;
  }

  if (HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0U)
  {
    return false;
  }

  memcpy(data, frame->data, frame->dlc);

  header.StdId = frame->id;
  header.ExtId = 0U;
  header.IDE = CAN_ID_STD;
  header.RTR = CAN_RTR_DATA;
  header.DLC = frame->dlc;
  header.TransmitGlobalTime = DISABLE;

  return (HAL_CAN_AddTxMessage(&hcan1, &header, data, &mailbox) == HAL_OK);
}

bool can_if_receive(can_if_frame_t *frame)
{
  if ((frame == NULL) || (s_rx_tail == s_rx_head))
  {
    return false;
  }

  *frame = s_rx_queue[s_rx_tail];
  s_rx_tail = (s_rx_tail + 1U) % CAN_RX_QUEUE_LEN;

  return true;
}

uint32_t can_if_lost_count(void)
{
  return s_rx_lost;
}

/**
  * @brief  Пришёл кадр в FIFO0: забрать все и сложить в очередь.
  */
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
  CAN_RxHeaderTypeDef header;
  uint8_t data[CAN_IF_MAX_DLC];
  can_if_frame_t frame;
  uint32_t next;

  if (hcan->Instance != CAN1)
  {
    return;
  }

  while (HAL_CAN_GetRxFifoFillLevel(hcan, CAN_RX_FIFO0) > 0U)
  {
    if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, &header, data) != HAL_OK)
    {
      break;
    }

    memset(&frame, 0, sizeof(frame));
    frame.id = (header.IDE == CAN_ID_EXT) ? header.ExtId : header.StdId;
    frame.t_ms = HAL_GetTick();
    frame.dlc = (header.DLC > CAN_IF_MAX_DLC) ? CAN_IF_MAX_DLC : (uint8_t)header.DLC;
    memcpy(frame.data, data, frame.dlc);

    next = (s_rx_head + 1U) % CAN_RX_QUEUE_LEN;

    if (next == s_rx_tail)
    {
      s_rx_lost++;
    }
    else
    {
      s_rx_queue[s_rx_head] = frame;
      s_rx_head = next;
    }
  }
}
