#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_uart.h"

static const char *TAG = "APP";

/* 第 1 步的临时消费者：只打印。第 4 步会把它换成 MQTT 上报 */
static void report_task(void *arg)
{
    QueueHandle_t queue = (QueueHandle_t)arg;
    SensorFrame_t f;

    for (;;)
    {
        if (xQueueReceive(queue, &f, portMAX_DELAY) == pdTRUE)
        {
            ESP_LOGI(TAG, "湿度=%d.%d%%RH 温度=%d.%d℃",

                     (int)f.humi_int, (int)f.humi_dec,
                     (int)f.temp_int, (int)f.temp_dec);
        }
    }
}

void app_main(void)
{
    QueueHandle_t frame_queue = Esp_Uart_Init();

    xTaskCreate(report_task, "report", 3072, frame_queue, 5, NULL);
}
