#pragma once
using gpio_num_t = int;
enum { GPIO_MODE_OUTPUT = 1 };
void gpio_reset_pin(int);
void gpio_set_level(int, int);
void gpio_set_direction(int, int);