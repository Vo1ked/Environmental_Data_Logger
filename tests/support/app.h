#pragma once
#include "app_config.h"
#include "app_types.h"
#include <stddef.h>
typedef unsigned TickType_t;
typedef struct app_watchdog_t {
	unsigned unused;
} app_watchdog_t;
typedef struct app_t {
	app_watchdog_t watchdog;
	void *flash_requests;
} app_t;
#define APP_WATCHDOG_FLASH 0
#define pdTRUE 1
#define portMAX_DELAY 0
#define pdMS_TO_TICKS(x) (x)
static inline void vTaskDelay(unsigned ticks) { (void)ticks; }
static inline void ulTaskNotifyTake(int clear, unsigned ticks) {
	(void)clear;
	(void)ticks;
}
static inline int xQueueReceive(void *queue, void *value, unsigned ticks) {
	(void)queue;
	(void)value;
	(void)ticks;
	return 0;
}
static inline void app_post(app_t *app, const app_event_t *event) {
	(void)app;
	(void)event;
}
static inline void app_watchdog_progress(app_watchdog_t *watchdog, unsigned channel) {
	(void)watchdog;
	(void)channel;
}
bool app_print(app_t *app, TickType_t timeout, const char *format, ...);
