#include "mqtt.h"
#include <stdio.h>
#include "esp_log.h"
#include "mqtt_client.h"
#include "cJSON.h"
#include <string.h>

#define ONENET_USER_NAME "VTtuB0i3an"
#define ONENET_CLIENT_ID "test"
#define ONENET_TOKEN_PASSWARD "version=2018-10-31&res=products%2FVTtuB0i3an&et=1858837176&method=sha1&sign=HhKqlA1W9H2billkW5VjqTVzUGc%3D"
#define ONENET_ADDRESS_URL "mqtt://183.230.40.96:1883"

/* 物模型 topic：上行是 post，平台的处理结果从 reply 回来 */
#define ONENET_TOPIC_PROP_POST \
    "$sys/" ONENET_USER_NAME "/" ONENET_CLIENT_ID "/thing/property/post"
#define ONENET_TOPIC_PROP_REPLY \
    "$sys/" ONENET_USER_NAME "/" ONENET_CLIENT_ID "/thing/property/post/reply"
// 云平台下发 订阅和回应
#define ONENET_TOPIC_PROP_SET \
    "$sys/" ONENET_USER_NAME "/" ONENET_CLIENT_ID "/thing/property/set"
#define ONENET_TOPIC_PROP_SET_REPLY \
    "$sys/" ONENET_USER_NAME "/" ONENET_CLIENT_ID "/thing/property/set_reply"

static const char *TAG = "MQTT";

static esp_mqtt_client_handle_t s_client;

/* 当前 LED 状态：收到下发时更新，随上报发回平台。
 * 不加这个，平台里的 LED0/LED1 永远停在你上次"设置"的值，
 * 手机开关显示的和 STM32 板上实际的灯就会长期不一致。 */
static bool s_led0 = false;
static bool s_led1 = false;

static bool topic_is(const esp_mqtt_event_handle_t e, const char *expect);
static void handle_property_set(const esp_mqtt_event_handle_t e);

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = event_data;

    // int msg_id;

    switch ((esp_mqtt_event_id_t)event_id)
    {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "已连接 OneNet");
        esp_mqtt_client_subscribe(event->client, ONENET_TOPIC_PROP_REPLY, 1);
        esp_mqtt_client_subscribe(event->client, ONENET_TOPIC_PROP_SET, 1);
        break;
    case MQTT_EVENT_DISCONNECTED:

        ESP_LOGI(TAG, "MQTT_EVENT_DISCONNECTED");
        break;
    case MQTT_EVENT_DATA:
        if (topic_is(event, ONENET_TOPIC_PROP_SET))
        {
            handle_property_set(event);
        }
        else
        {
            /* 除了 set，还有 post/reply 也走这里，先打印出来 */
            ESP_LOGI(TAG, "下行 topic=%.*s", event->topic_len, event->topic);
            ESP_LOGI(TAG, "下行 内容=%.*s", event->data_len, event->data);
        }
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
// 上报温湿度 + 两个 LED 的实际状态
esp_err_t Mqtt_Report_Sensor(const SensorFrame_t *f)
{
    static uint32_t s_msg_id = 0;
    char payload[256];
    int len;

    /* 没连上直接丢：QoS 1 在断开时会进 outbox 缓存，恢复后补发过期数据 */
    if (!Mqtt_Is_Connected())
    {
        return ESP_ERR_INVALID_STATE;
    }

    /* LED0/LED1 一起报，平台上的值才和板子上的灯一致，
     * 手机开关也就不会出现"自动打开但灯不亮" */
    len = snprintf(payload, sizeof(payload),
                   "{\"id\":\"%lu\",\"version\":\"1.0\",\"params\":{"
                   "\"Tem\":{\"value\":%d},"
                   "\"Hum\":{\"value\":%d},"
                   "\"LED0\":{\"value\":%s},"
                   "\"LED1\":{\"value\":%s}}}",
                   (unsigned long)(++s_msg_id),
                   f->temp_int,
                   f->humi_int,
                   s_led0 ? "true" : "false",
                   s_led1 ? "true" : "false");

    if (esp_mqtt_client_publish(s_client, ONENET_TOPIC_PROP_POST,
                                payload, len, 1, 0) < 0)
    {
        ESP_LOGE(TAG, "publish 失败");
        return ESP_FAIL;
    }

    return ESP_OK;
}

/* event->topic 不以 '\0' 结尾，必须带长度比较 */
static bool topic_is(const esp_mqtt_event_handle_t e, const char *expect)
{
    size_t n = strlen(expect);
    return (e->topic_len == (int)n) && (strncmp(e->topic, expect, n) == 0);
}

static void App_OnPropertySet(const char *key, bool on)
{
    if (strcmp(key, "LED0") == 0)
    {
        Esp_Uart_Send_Cmd(ESP_CMD_LED0, on ? 1 : 0);
        s_led0 = on; /* 记住状态，下一次上报带给平台 */
        ESP_LOGI(TAG, "→ 已下发 LED0 %s", on ? "开" : "关");
    }
    else if (strcmp(key, "LED1") == 0)
    {
        Esp_Uart_Send_Cmd(ESP_CMD_LED1, on ? 1 : 0);
        s_led1 = on;
        ESP_LOGI(TAG, "→ 已下发 LED1 %s", on ? "开" : "关");
    }
    else
    {
        ESP_LOGW(TAG, "未知属性: %s", key);
    }
}

/* 处理平台下发的属性设置 */
static void handle_property_set(const esp_mqtt_event_handle_t e)
{
    char buf[256];
    char reply[128];
    cJSON *root;
    cJSON *id;
    cJSON *params;
    cJSON *item;

    /* 长度先校验，防止越界 */
    if (e->data_len <= 0 || e->data_len >= (int)sizeof(buf))
    {
        ESP_LOGE(TAG, "下发长度异常: %d", e->data_len);
        return;
    }

    /* 拷出来补 '\0'：event->data 不是 C 字符串 */
    memcpy(buf, e->data, e->data_len);
    buf[e->data_len] = '\0';
    ESP_LOGI(TAG, "收到属性设置: %s", buf);

    root = cJSON_Parse(buf);
    if (root == NULL)
    {
        ESP_LOGE(TAG, "JSON 解析失败");
        return;
    }

    id = cJSON_GetObjectItem(root, "id"); /* 回复时要原样带回 */
    params = cJSON_GetObjectItem(root, "params");

    /* 遍历 params：{"LED0":true} 或 {"LED0":true,"LED1":false} */
    if (cJSON_IsObject(params))
    {
        cJSON_ArrayForEach(item, params)
        {
            /* 物模型 bool 属性下发 true/false；万一平台发 0/1 也兜住 */
            bool on = cJSON_IsTrue(item) ||
                      (cJSON_IsNumber(item) && item->valueint != 0);
            App_OnPropertySet(item->string, on);
        }
    }

    /* 必须回复：平台是请求-应答模型，不回就一直显示超时 */
    snprintf(reply, sizeof(reply),
             "{\"id\":\"%s\",\"code\":200,\"msg\":\"success\"}",
             cJSON_IsString(id) ? id->valuestring : "0");

    esp_mqtt_client_publish(e->client, ONENET_TOPIC_PROP_SET_REPLY, reply, 0, 1, 0);
    ESP_LOGI(TAG, "已回复: %s", reply);

    cJSON_Delete(root); /* 不释放会内存泄漏，每次下发漏几十字节 */
}
