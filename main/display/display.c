#include "app.h"
#include "font.h"
#include "time/app_time.h"
#include "ui/ui.h"
#include "volk_core/devices/oled_SSD1306.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static void text(oled_SSD1306_t *oled, int x, int y, const char *value, unsigned scale) {
	for (; *value && x < 128; ++value, x += 6 * (int)scale) {
		const uint8_t *columns = glyph_columns(*value);
		for (unsigned column = 0; column < 5; ++column)
			for (unsigned row = 0; row < 7; ++row) {
				if (!(columns[column] & (1U << row)))
					continue;
				for (unsigned dx = 0; dx < scale; ++dx)
					for (unsigned dy = 0; dy < scale; ++dy) {
						int px = x + (int)(column * scale + dx), py = y + (int)(row * scale + dy);
						if (px >= 0 && px < 128 && py >= 0 && py < 64)
							oled_SSD1306_set_pixel(oled, (uint8_t)px, (uint8_t)py, true);
					}
			}
	}
}

static void draw_status(oled_SSD1306_t *oled, const display_request_t *view) {
	char line[32], date[24] = "---- -- -- --:--:--";
	const app_sample_t *sample = &view->sample;
	const char *mode = view->storage.error ? "ERROR" : view->logging ? "ON" : "OFF";
	oled_SSD1306_clear(oled, false);
	snprintf(line, sizeof(line), "LOG %s  RAM:%" PRIu32, mode, view->storage.buffered);
	text(oled, 0, 0, line, 1);
	if (sample->rtc_valid)
		app_time_format(sample->record.timestamp, date, sizeof(date), true);
	snprintf(line, sizeof(line), "%.10s %s", date, sample->archived ? "ARCHIVE" : sample->rtc_valid ? "" : "RTC ERR");
	text(oled, 0, 8, line, 1);
	/* Keep large time digits below the yellow band (rows 0..15). */
	text(oled, 16, 18, sample->rtc_valid ? date + 11 : "--:--:--", 2);
	if (sample->climate_valid) {
		snprintf(line, sizeof(line), "T:%.2f C H:%.1f%%", sample->record.temperature / 100.0, sample->record.humidity / 100.0);
		text(oled, 0, 36, line, 1);
		snprintf(line, sizeof(line), "P:%" PRIu32 " mmHg", sample->record.pressure);
	} else {
		text(oled, 0, 36, "BME280 ERROR", 1);
		snprintf(line, sizeof(line), "T:-- H:-- P:--");
	}
	text(oled, 0, 45, line, 1);
	snprintf(line, sizeof(line), "%" PRIu32 "/%" PRIu32 " KiB  N:%u s", view->storage.used_bytes / 1024, view->storage.size / 1024, APP_LOG_INTERVAL_SECONDS);
	text(oled, 0, 56, line, 1);
}

static void hold_bar(oled_SSD1306_t *oled, unsigned percent) {
	for (unsigned x = 0; x < 128U * percent / 100U; ++x)
		for (unsigned y = 61; y < 64; ++y)
			oled_SSD1306_set_pixel(oled, x, y, true);
}

static void draw(oled_SSD1306_t *oled, const display_request_t *view) {
	const app_ui_view_t *ui = &view->ui;
	char line[32];
	oled_SSD1306_clear(oled, false);
	switch (ui->screen) {
	case SCREEN_STATUS:
		draw_status(oled, view);
		break;
	case SCREEN_MENU:
		snprintf(line, sizeof(line), "MENU %u/%u LOG:%s", ui->menu + 1, ui_menu_count(), view->logging ? "ON" : "OFF");
		text(oled, 0, 0, line, 1);
		text(oled, 12, 17, ui_menu_label((ui->menu + ui_menu_count() - 1) % ui_menu_count()), 1);
		for (int y = 29; y < 36; ++y)
			oled_SSD1306_set_pixel(oled, 2, y, true);
		text(oled, 12, 29, ui_menu_label(ui->menu), 1);
		text(oled, 12, 41, ui_menu_label((ui->menu + 1) % ui_menu_count()), 1);
		text(oled, 0, 53, "HOLD: OK CLICK: BACK", 1);
		hold_bar(oled, ui->hold_percent);
		break;
	case SCREEN_CONFIRM_ERASE:
		text(oled, 0, 0, "ERASE FLASH + RAM?", 1);
		text(oled, 0, 16, "Cannot undo", 1);
		text(oled, 0, 30, ui->confirm_delete ? "Cancel   [DELETE]" : "[Cancel]  DELETE", 1);
		text(oled, 0, 49, "HOLD: OK CLICK: BACK", 1);
		hold_bar(oled, ui->hold_percent);
		break;
	case SCREEN_READ:
		snprintf(line, sizeof(line), "%s %" PRIu32 "/%" PRIu32, ui->ram ? "RAM" : "FLASH", ui->total ? ui->index + 1 : 0, ui->total);
		text(oled, 0, 0, line, 1);
		if (ui->loading)
			text(oled, 0, 24, "Loading...", 1);
		else if (!ui->total)
			text(oled, 0, 24, "No records", 1);
		else {
			char date[24];
			app_time_format(ui->record.timestamp, date, sizeof(date), true);
			text(oled, 0, 16, date, 1);
			snprintf(line, sizeof(line), "T:%.2f C H:%.1f%%", ui->record.temperature / 100.0, ui->record.humidity / 100.0);
			text(oled, 0, 28, line, 1);
			snprintf(line, sizeof(line), "P:%" PRIu32 " mmHg", ui->record.pressure);
			text(oled, 0, 39, line, 1);
		}
		text(oled, 0, 48, ui->ram ? "RAM SNAPSHOT" : "TURN: PREV / NEXT", 1);
		text(oled, 0, 57, "CLICK: EXIT", 1);
		break;
	case SCREEN_HELP:
		text(oled, 0, 0, "ENCODER HELP", 1);
		text(oled, 0, 16, "TURN: SELECT / READ", 1);
		text(oled, 0, 28, "HOLD: EXECUTE", 1);
		text(oled, 0, 40, "CLICK: STATUS", 1);
		text(oled, 0, 56, "sleep: SCREEN OFF", 1);
		break;
	case SCREEN_MESSAGE:
		text(oled, 0, 0, "RESULT", 1);
		text(oled, 0, 24, ui->message, 1);
		text(oled, 0, 56, "CLICK: STATUS", 1);
		break;
	case SCREEN_OFF:
		break;
	}
}

void display_task(void *argument) {
	app_t *app = argument;
	static oled_SSD1306_t oled;
	bool available = false;
	bool powered = true;
	uint64_t retry_at = 0;
	ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
	display_request_t view;
	for (;;) {
		xQueueReceive(app->display_requests, &view, portMAX_DELAY);
		app_event_t reply = {.kind = EVENT_DISPLAY};
		if (app_now_ms() >= retry_at && xSemaphoreTake(app->i2c_mutex, pdMS_TO_TICKS(250)) == pdTRUE) {
			if (!available && app_i2c_ready(app)) {
				if (!oled.initialized || oled_SSD1306_deinit(&oled) == I2C_RESULT_OK) {
					const oled_SSD1306_config_t config = {.bus = &app->i2c, .address = CONFIG_EDL_OLED_ADDRESS, .height = 64};
					available = oled_SSD1306_init(&oled, &config) == I2C_RESULT_OK;
					if (available)
						available = oled_SSD1306_set_contrast(&oled, CONFIG_EDL_OLED_CONTRAST) == I2C_RESULT_OK;
					powered = true;
				}
			}
			if (available) {
				if (view.ui.screen == SCREEN_OFF) {
					available = oled_SSD1306_set_power(&oled, false) == I2C_RESULT_OK;
					if (available)
						powered = false;
				} else {
					draw(&oled, &view);
					available = oled_SSD1306_update(&oled) == I2C_RESULT_OK;
					if (available && !powered) {
						available = oled_SSD1306_set_power(&oled, true) == I2C_RESULT_OK;
						if (available)
							powered = true;
					}
				}
			}
			xSemaphoreGive(app->i2c_mutex);
			if (!available)
				retry_at = app_now_ms() + 5000;
			reply.success = available;
		}
		app_post(app, &reply);
	}
}
