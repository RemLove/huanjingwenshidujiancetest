#pragma once
#include "esp_uart.h"

void Mqtt_Init(void);

bool Mqtt_Is_Connected(void);
esp_err_t Mqtt_Report_Sensor(const SensorFrame_t *f);
