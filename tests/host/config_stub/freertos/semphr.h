#pragma once
// Host stand-in for the ESP-IDF header, so config.c builds for test_config.
typedef void* SemaphoreHandle_t;
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void){return (void*)1;}
static inline int xSemaphoreTake(SemaphoreHandle_t s,int t){(void)s;(void)t;return 1;}
static inline int xSemaphoreGive(SemaphoreHandle_t s){(void)s;return 1;}
