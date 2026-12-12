#pragma once
// Host stand-in for the ESP-IDF header, so config.c builds for test_config.
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
