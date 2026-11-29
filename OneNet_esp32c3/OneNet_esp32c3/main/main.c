#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_uart.h"
#include "wifi.h"
#include "mqtt.h"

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

            if (Mqtt_Report_Sensor(&f) != ESP_OK)
            {
                ESP_LOGW(TAG, "跳过上报(MQTT 未连接)");
            }
        }
    }
}

static void test_task(void *arg)
{
    for (;;)
    {
        Esp_Uart_Send_Cmd(ESP_CMD_LED0, 1);
        vTaskDelay(pdMS_TO_TICKS(1000));
        Esp_Uart_Send_Cmd(ESP_CMD_LED0, 0);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void app_main(void)
{

    if (!Wifi_Init())
    {
        ESP_LOGE(TAG, "wifi 连不上，停止");
        return;
    }

    QueueHandle_t frame_queue = Esp_Uart_Init();

    xTaskCreate(report_task, "report", 3072, frame_queue, 5, NULL);

    // xTaskCreate(test_task, "test", 2048, NULL, 5, NULL);

    Mqtt_Init();
}
