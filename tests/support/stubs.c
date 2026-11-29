#include "app.h"
#include "time/app_time.h"
#include <stdio.h>

bool app_print(app_t *app, TickType_t timeout, const char *format, ...) {
	(void)app;
	(void)timeout;
	(void)format;
	return true;
}
bool app_time_parse(const char *text, uint64_t *timestamp) {
	(void)text;
	(void)timestamp;
	return false; /* Date conversion has its own implementation, outside these tests. */
}
void app_time_format_uart(uint64_t timestamp, char *text, size_t capacity) {
	(void)timestamp;
	snprintf(text, capacity, "test time");
}
