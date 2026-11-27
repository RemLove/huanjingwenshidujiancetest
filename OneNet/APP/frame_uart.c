#include "frame_uart.h"


void Frame_Uart_Send(const DHT11_Data_TypeDef* dht11_data)
{
    uint8_t frame[FRAME_LEN];
    uint8_t sum=0;
    frame[0]=FRAME_HEAD0;
    frame[1]=FRAME_HEAD1;
    frame[2]=dht11_data->humi_int;
    frame[3]=dht11_data->humi_dec;
    frame[4]=dht11_data->temp_int;
    frame[5]=dht11_data->temp_dec;
    sum=(uint8_t)(frame[2] + frame[3] + frame[4] + frame[5]);
    frame[6]=sum;

    HAL_UART_Transmit(&huart2,frame,FRAME_LEN,DELAY_TIME_OUT_MS);
    HAL_UART_Transmit(&huart1, frame, FRAME_LEN, DELAY_TIME_OUT_MS);
}

