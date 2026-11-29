#include "uart_recive_cmd.h"
#include "usart.h"
#include "led.h"
/* 下行帧：| 0x55 | 0xAA | cmd | val | sum |，共 5 字节 */
#define CMD_HEAD0 0x55U
#define CMD_HEAD1 0xAAU

#define CMD_ID_LED0 0x01U
#define CMD_ID_LED1 0x02U
#define FRAME_LEN 5
typedef enum
{
    RX_WAIT_HEAD0 = 0, /* 等第一个帧头 0x55 */
    RX_WAIT_HEAD1,     /* 等第二个帧头 0xAA */
    RX_WAIT_CMD,       /* 等命令字 */
    RX_WAIT_VAL,       /* 等参数 */
    RX_WAIT_SUM        /* 等校验和 */
} CmdRxState_t;

static CmdRxState_t state = RX_WAIT_HEAD0;

static uint8_t frame[FRAME_LEN] = {0};

static uint8_t s_rx_byte;

static void Cmd_Execute(uint8_t cmd, uint8_t val)
{
    switch (cmd)
    {
    case CMD_ID_LED0:
        if (val != 0U)
        {
            Led0_On();
        }
        else
        {
            Led0_Off();
        }
        break;

    case CMD_ID_LED1:
        if (val != 0U)
        {
            Led1_On();
        }
        else
        {
            Led1_Off();
        }
        break;

    default:
        break;
    }
}

// 每收一个字节进一次中断
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    // 不是串口二的中断直接返回
    if (huart->Instance != USART2)
    {
        return;
    }

    /* 下行字节到达探针：调试时取消下面这行的注释
     *   LED1 以约 10Hz 翻转 -> 字节到位
     *   LED1 全灭            -> 字节没到（查线序 / 共地 / PA3 是否被板载收发器占用）
     * 平时保持注释，否则 LED1 会常半亮，干扰 LED1 命令的观察
     */
    /* HAL_GPIO_TogglePin(LED1_GPIO_Port, LED1_Pin); */

    switch (state)
    {
    case RX_WAIT_HEAD0:
        if (s_rx_byte == CMD_HEAD0)
        {
            frame[RX_WAIT_HEAD0] = s_rx_byte;
            state = RX_WAIT_HEAD1;
        }
        break;
    case RX_WAIT_HEAD1:
        if (s_rx_byte == CMD_HEAD1)
        {
            frame[RX_WAIT_HEAD1] = s_rx_byte;
            state = RX_WAIT_CMD;
        }
        else
        {
            state = RX_WAIT_HEAD0;
        }
        break;
    case RX_WAIT_CMD:
        frame[RX_WAIT_CMD] = s_rx_byte;
        state = RX_WAIT_VAL;
        break;
    case RX_WAIT_VAL:
        frame[RX_WAIT_VAL] = s_rx_byte;
        state = RX_WAIT_SUM;
        break;
    case RX_WAIT_SUM:
        if ((uint8_t)(frame[RX_WAIT_CMD] + frame[RX_WAIT_VAL]) == s_rx_byte)
        {
            frame[RX_WAIT_SUM] = s_rx_byte;
            Cmd_Execute(frame[2], frame[3]);
        }
        state = RX_WAIT_HEAD0;
        break;
    default:
        state = RX_WAIT_HEAD0;
        break;
    }
    HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1);
}

void Uart_Recive_Start(void)
{
    HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1);
}
