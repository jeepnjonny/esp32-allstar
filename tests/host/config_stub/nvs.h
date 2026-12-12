#pragma once
// Host stand-in for the ESP-IDF header, so config.c builds for test_config.
#include <stddef.h>
typedef int nvs_handle_t; typedef int esp_err_t;
#define ESP_OK 0
#define NVS_READONLY 0
#define NVS_READWRITE 1
static inline esp_err_t nvs_open(const char*a,int b,nvs_handle_t*h){(void)a;(void)b;(void)h;return 1;}
static inline esp_err_t nvs_get_str(nvs_handle_t h,const char*k,char*o,size_t*l){(void)h;(void)k;(void)o;(void)l;return 1;}
static inline esp_err_t nvs_set_str(nvs_handle_t h,const char*k,const char*v){(void)h;(void)k;(void)v;return 1;}
static inline esp_err_t nvs_get_blob(nvs_handle_t h,const char*k,void*o,size_t*l){(void)h;(void)k;(void)o;(void)l;return 1;}
static inline esp_err_t nvs_set_blob(nvs_handle_t h,const char*k,const void*v,size_t l){(void)h;(void)k;(void)v;(void)l;return 1;}
static inline esp_err_t nvs_commit(nvs_handle_t h){(void)h;return 1;}
static inline void nvs_close(nvs_handle_t h){(void)h;}
static inline esp_err_t nvs_erase_all(nvs_handle_t h){(void)h;return 1;}
static inline esp_err_t nvs_erase_key(nvs_handle_t h,const char*k){(void)h;(void)k;return 1;}
