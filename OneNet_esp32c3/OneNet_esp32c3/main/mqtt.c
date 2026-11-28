#include "mqtt.h"
#include <stdio.h>
#include "esp_log.h"
#include "mqtt_client.h"

#define ONENET_USER_NAME "VTtuB0i3an"
#define ONENET_CLIENT_ID "test"
#define ONENET_TOKEN_PASSWARD "version=2018-10-31&res=products%2FVTtuB0i3an&et=1858837176&method=sha1&sign=HhKqlA1W9H2billkW5VjqTVzUGc%3D"
#define ONENET_ADDRESS_URL "mqtt://183.230.40.96:1883"

/* 物模型 topic：上行是 post，平台的处理结果从 reply 回来 */
#define ONENET_TOPIC_PROP_POST \
    "$sys/" ONENET_USER_NAME "/" ONENET_CLIENT_ID "/thing/property/post"
#define ONENET_TOPIC_PROP_REPLY \
    "$sys/" ONENET_USER_NAME "/" ONENET_CLIENT_ID "/thing/property/post/reply"

static const char *TAG = "MQTT";

static esp_mqtt_client_handle_t s_client;

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = event_data;

    // int msg_id;

    switch ((esp_mqtt_event_id_t)event_id)
    {
    case MQTT_EVENT_CONNECTED: // 连接到了会订阅一下onenet消息

        ESP_LOGI(TAG, "已连接 OneNet");
        /* 订阅上报结果的回复 topic，平台拒绝数据时会在这里说明原因 */
        esp_mqtt_client_subscribe(event->client, ONENET_TOPIC_PROP_REPLY, 1);
        break;
    case MQTT_EVENT_DISCONNECTED:

        ESP_LOGI(TAG, "MQTT_EVENT_DISCONNECTED");
        break;
    case MQTT_EVENT_DATA:
        /* 平台对上报的应答：code 200 表示接收成功，其它值看 msg 内容 */
        ESP_LOGI(TAG, "下行应答: %.*s", event->data_len, event->data);
        break;
    case MQTT_EVENT_ERROR:
        if (event->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED)
        {
            /* 最常见：4 = 用户名/密码错，通常是 token 过期或算错 */
            ESP_LOGE(TAG, "连接被拒绝，返回码=%d",
                     event->error_handle->connect_return_code);
        }
        else if (event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT)
        {
            ESP_LOGE(TAG, "TCP 层错误 errno=%d",
                     event->error_handle->esp_transport_sock_errno);
        }
        else
        {
            ESP_LOGE(TAG, "其它错误 type=%d", event->error_handle->error_type);
        }
        break;

    default:
        break;
    }
}

static void mqtt_config(void)
{
    // 配置
    esp_mqtt_client_config_t mqtt_cfg = {0};
    mqtt_cfg.broker.address.uri = ONENET_ADDRESS_URL;
    mqtt_cfg.credentials.client_id = ONENET_CLIENT_ID;
    mqtt_cfg.credentials.username = ONENET_USER_NAME;
    mqtt_cfg.credentials.authentication.password = ONENET_TOKEN_PASSWARD;
    // 创建
    s_client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(s_client);
}

void Mqtt_Init(void)
{
    mqtt_config();
}

bool Mqtt_Is_Connected(void)
{
    if (s_client == NULL)
    {
        return false;
    }
    return esp_mqtt_client_get_state(s_client) == MQTT_CLIENT_STATE_CONNECTED;
}

esp_err_t Mqtt_Report_Sensor(const SensorFrame_t *f)
{
    static uint32_t s_msg_id = 0;
    char payload[192];
    int len;

    /* 没连上直接丢：QoS 1 在断开时会进 outbox 缓存，恢复后补发过期数据 */
    if (!Mqtt_Is_Connected())
    {
        return ESP_ERR_INVALID_STATE;
    }

    len = snprintf(payload, sizeof(payload),
                   "{\"id\":\"%lu\",\"version\":\"1.0\",\"params\":{"
                   "\"Tem\":{\"value\":%d},"
                   "\"Hum\":{\"value\":%d}}}",
                   (unsigned long)(++s_msg_id),
                   f->temp_int,
                   f->humi_int);

    if (esp_mqtt_client_publish(s_client, ONENET_TOPIC_PROP_POST,
                                payload, len, 1, 0) < 0)
    {
        ESP_LOGE(TAG, "publish 失败");
        return ESP_FAIL;
    }

    return ESP_OK;
}
