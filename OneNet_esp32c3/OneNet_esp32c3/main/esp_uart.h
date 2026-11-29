#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include "driver/uart.h"
#include "driver/gpio.h"    /* GPIO_NUM_x 的定义在这里 */
#include "freertos/queue.h" /* QueueHandle_t，别靠 driver/uart.h 间接带 */

#define UART_PORT UART_NUM_1
#define UART_TX_PIN GPIO_NUM_5
#define UART_RX_PIN GPIO_NUM_4
#define UART_BUF_SIZE 1024

#define FRAME_HEAD0 0xAA
#define FRAME_HEAD1 0x55
#define FRAME_LEN 8
#define FRAME_BODY_LEN 4

/* ---- 下行命令帧：ESP32 -> STM32，共 5 字节 ---- */
#define ESP_CMD_HEAD0 0x55
#define ESP_CMD_HEAD1 0xAA
#define ESP_CMD_LEN 5
#define ESP_CMD_LED0 0x01
#define ESP_CMD_LED1 0x02

/* 拆出来的一帧数据 */
typedef struct
{
    uint8_t humi_int; /* 湿度整数部分 %RH */
    uint8_t humi_dec; /* 湿度小数部分 */
    uint8_t temp_int; /* 温度整数部分 ℃ */
    uint8_t temp_dec; /* 温度小数部分 */
} SensorFrame_t;

QueueHandle_t Esp_Uart_Init(void);

void Esp_Uart_Send_Cmd(uint8_t cmd, uint8_t val);
