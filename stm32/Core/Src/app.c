// Модуль 4.1 — UART між мікроконтролерами, сторона STM32F411.
//
//   кнопка KEY натиснута    -> байт 'T' на ESP32
//   від ESP32 прийшов 'T'   -> LED на платі змінює стан
//
// USART2, 9600 8N1: PA2 (TX) -> GPIO18 ESP32, PA3 (RX) <- GPIO17 ESP32, GND — GND.

#include "app.h"

#include <stdbool.h>

#include "main.h"

#define CMD_TOGGLE_LED  'T'     // та сама команда, що в прошивці ESP32
#define DEBOUNCE_MS     30U
#define TX_TIMEOUT_MS   10U     // один байт на 9600 бод іде близько 1 мс

extern UART_HandleTypeDef huart2;

static uint8_t s_rx_byte;       // сюди переривання кладе прийнятий байт

static void start_receive(void)
{
  // Якщо приймання вже триває, HAL поверне HAL_BUSY — це не помилка.
  (void)HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1);
}

// true один раз на кожне натискання; брязкіт контактів ігнорується.
static bool button_was_pressed(void)
{
  static bool pressed;          // стан після захисту від брязкоту
  static bool last_raw;
  static uint32_t changed_at;

  const uint32_t now = HAL_GetTick();
  const bool raw = HAL_GPIO_ReadPin(BUTTON_GPIO_Port, BUTTON_Pin) == GPIO_PIN_RESET;

  if (raw != last_raw)
  {
    last_raw = raw;
    changed_at = now;
  }
  if (raw == pressed || now - changed_at < DEBOUNCE_MS)
  {
    return false;
  }
  pressed = raw;
  return pressed;
}

void app_init(void)
{
  start_receive();
}

void app_loop(void)
{
  if (button_was_pressed())
  {
    const uint8_t command = CMD_TOGGLE_LED;
    if (HAL_UART_Transmit(&huart2, &command, 1, TX_TIMEOUT_MS) != HAL_OK)
    {
      Error_Handler();
    }
  }
}

// HAL викликає це з переривання, коли байт прийнято.
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART2)
  {
    if (s_rx_byte == CMD_TOGGLE_LED)
    {
      HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
    }
    start_receive();            // HAL приймає рівно стільки, скільки просили, тому просимо знову
  }
}

// Після переповнення HAL зупиняє приймання. Без цього плата «оглухла» б до перезапуску.
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART2)
  {
    start_receive();
  }
}
