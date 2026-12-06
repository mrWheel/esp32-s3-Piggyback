#pragma once

//-- Host shim used only by tools/font_check (compiled with
//-- -DTFT_EC11_HOST_TEST); the target build uses the real ESP-IDF headers.

#include <stdint.h>

typedef uint32_t TickType_t;
typedef int BaseType_t;
#define pdTRUE 1
#define pdFALSE 0
#define portMAX_DELAY ((TickType_t)0xffffffffU)
