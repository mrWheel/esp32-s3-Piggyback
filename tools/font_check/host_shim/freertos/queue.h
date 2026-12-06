#pragma once

//-- Host shim used only by tools/font_check (compiled with
//-- -DTFT_EC11_HOST_TEST); the target build uses the real ESP-IDF headers.

typedef void* QueueHandle_t;
