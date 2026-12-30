/* SPDX-License-Identifier: Apache-2.0 */
#ifndef TEST_GPIO_H
#define TEST_GPIO_H
#include <stdbool.h>
enum { GPIO_IN, GPIO_OUT, GPIO_FUNC_SIO };
void gpio_init(unsigned pin);
void gpio_set_dir(unsigned pin, bool output);
void gpio_set_function(unsigned pin, unsigned function);
void gpio_pull_up(unsigned pin);
void gpio_put(unsigned pin, bool high);
bool gpio_get(unsigned pin);
#endif
