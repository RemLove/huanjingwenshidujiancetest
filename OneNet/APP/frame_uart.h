#ifndef __FRAME_UART_H
#define __FRAME_UART_H

#include "dht11.h"
#include "usart.h"

//定义帧格式 stm32 To esp32
/* |AA  |55  |湿度整 |湿度小 |温度整 |温度小 |校验和 |  *///验和 = 字节 2~5 之和的低 8 位和
#define FRAME_HEAD0 0XAA
#define FRAME_HEAD1 0X55
#define DATA_LEN    4U
#define FRAME_LEN   7U

#define DELAY_TIME_OUT_MS 1000U 


void Frame_Uart_Send(const DHT11_Data_TypeDef* dht11_data);

#endif
