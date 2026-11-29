#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
bool app_time_parse(const char *text, uint64_t *timestamp);
void app_time_format_uart(uint64_t timestamp, char *text, size_t capacity);
