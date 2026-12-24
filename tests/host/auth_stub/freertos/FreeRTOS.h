#pragma once
// Host stand-in for the ESP-IDF header, so authlimit.c builds for test_authlimit.
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(m) ((void)(m))
#define portEXIT_CRITICAL(m)  ((void)(m))
