#pragma once
// Host stand-in for the ESP-IDF header, so config.c builds for test_config.
#define portMAX_DELAY 0
#define pdMS_TO_TICKS(x) (x)
static inline void vTaskDelay(int t){(void)t;}
