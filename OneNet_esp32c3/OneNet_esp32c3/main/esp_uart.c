#include "esp_uart.h"
#include "esp_log.h"

static const char *TAG = "ESP_UART";

/* 拆帧状态机的四个状态 */
typedef enum
{
    ST_HEAD0 = 0, /* 等第一个帧头 0xAA */
    ST_HEAD1,     /* 等第二个帧头 0x55 */
    ST_BODY,      /* 收 4 个数据字节 */
    ST_SUM        /* 收校验和 */
} FrameState_t;

// QueueHandle_t queue_handle = xQueueCreate(64, sizeof(SensorFrame_t));

static void uart_rx_task(void *arg)
{
    QueueHandle_t queue_handle = (QueueHandle_t)arg;
    uint8_t byte;
    FrameState_t state = ST_HEAD0;
    uint8_t body[FRAME_BODY_LEN]; // 接收data
    uint8_t count = 0;
    SensorFrame_t frame;
    while (1)
    {

        // uart_read_bytes(UART_PORT, &byte, 1, pdMS_TO_TICKS(20));
        int n = uart_read_bytes(UART_PORT, &byte, 1, pdMS_TO_TICKS(20));
        if (n <= 0)
        {
            /* 20ms 没新字节：半帧卡住就复位，别让状态机带着陈旧数据往前跑 */
            state = ST_HEAD0;
            count = 0;
            continue;
        }
        switch (state)
        {
        case ST_HEAD0:
            if (byte == 0xAA)
            {
                state = ST_HEAD1;
            }
            break;
        case ST_HEAD1:
            if (byte == 0x55)
            {
                // 去接收数据阶段
                state = ST_BODY;
            }
            else
            {
                state = ST_HEAD0;
            }
            break;
        case ST_BODY:
            // 开始接收数据了
            body[count] = byte;
            count++;
            if (count >= 4)
                state = ST_SUM;
            break;
        case ST_SUM:
        {
            uint8_t sum = 0U;
            uint8_t i;

            for (i = 0U; i < FRAME_BODY_LEN; i++)
            {
                sum = (uint8_t)(sum + body[i]);
            }
            if (sum == byte) // 如果校验和正确->发送
            {
                frame.humi_int = body[0];
                frame.humi_dec = body[1];
                frame.temp_int = body[2];
                frame.temp_dec = body[3];
                xQueueSend(queue_handle, &frame, 0);
            }
            // 校验和不正确和校验和正确发送数据之后逻辑
            state = ST_HEAD0;
            count = 0;
            break;
        }
        default:
            state = ST_HEAD0;
            count = 0;
            break;
        };
    }
}

QueueHandle_t Esp_Uart_Init(void)
{
    // 1.配置uart1
    uart_config_t esp_uart = {0};
    esp_uart.baud_rate = 115200;
    esp_uart.data_bits = UART_DATA_8_BITS;
    esp_uart.parity = UART_PARITY_DISABLE;
    esp_uart.stop_bits = UART_STOP_BITS_1;
    esp_uart.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    esp_uart.source_clk = UART_SCLK_DEFAULT;
    uart_param_config(UART_PORT, &esp_uart);
    // 2.端口映射 `uart_set_pin` 负责把 UART1 信号接到 GPIO4/5 上
    // （ESP32 的引脚可通过 GPIO 矩阵灵活映射，所以要手动指定）
    uart_set_pin(UART_PORT, UART_TX_PIN, UART_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    // 3.安装驱动
    uart_driver_install(UART_PORT, UART_BUF_SIZE, UART_BUF_SIZE, 0, NULL, 0);
    // 4.创建esp32接收到stm32的任务
    QueueHandle_t queue_handle = xQueueCreate(64, sizeof(SensorFrame_t));
    xTaskCreate(uart_rx_task, "uart_rx", 3072, queue_handle, 10, NULL);
    // 5.返回队列真实数据
    return queue_handle;
}

// 命令帧格式 | 0x55 | 0xAA | cmd | val | sum |
void Esp_Uart_Send_Cmd(uint8_t cmd, uint8_t val)
{
    uint8_t frame[ESP_CMD_LEN];

    frame[0] = ESP_CMD_HEAD0;
    frame[1] = ESP_CMD_HEAD1;
    frame[2] = cmd;
    frame[3] = val;
    frame[4] = (uint8_t)(frame[2] + frame[3]);

    /* 每条下发都打出来：一次只应该有一行，出现两行说明云端下发了两个属性 */
    ESP_LOGI(TAG, "TX -> %02X %02X %02X %02X %02X",
             frame[0], frame[1], frame[2], frame[3], frame[4]);

    uart_write_bytes(UART_PORT, frame, ESP_CMD_LEN);
}
