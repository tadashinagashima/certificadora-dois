#pragma once
using TaskHandle_t = void*;
int xTaskCreatePinnedToCore(void (*)(void*), const char*, unsigned, void*, int,
                            void**, int);
int xTaskNotify(void*, uint32_t, int);
int xTaskNotifyWait(unsigned, unsigned, uint32_t*, unsigned);