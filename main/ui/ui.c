#include "ui.h"
#include "app_config.h"
#include <stdio.h>

static const struct {
	const char *label;
	app_command_kind_t command;
} menu[] = {{"status", APP_STATUS}, {"log on", APP_LOG_ON}, {"log off", APP_LOG_OFF}, {"flush", APP_FLUSH}, {"read", APP_READ}, {"read RAM", APP_READ_RAM}, {"sleep", APP_SLEEP}, {"erase", APP_ERASE}, {"help", APP_HELP}};

unsigned ui_menu_count(void) { return sizeof(menu) / sizeof(menu[0]); }
const char *ui_menu_label(unsigned index) { return index < ui_menu_count() ? menu[index].label : ""; }

void ui_status(app_ui_t *ui) {
	ui->view.screen = SCREEN_STATUS;
	ui->view.hold_percent = 0;
	ui->sleep_pending = false;
	ui->read_open = false;
	++ui->session;
	ui->dirty = true;
}

void ui_init(app_ui_t *ui, uint64_t now) {
	*ui = (app_ui_t){.last_activity = now};
	ui_status(ui);
}

void ui_message(app_ui_t *ui, const char *message, uint64_t now) {
	/* A completed background command must not turn a sleeping screen on. */
	if (ui->view.screen == SCREEN_OFF)
		return;
	ui_status(ui);
	ui->view.screen = SCREEN_MESSAGE;
	snprintf(ui->view.message, sizeof(ui->view.message), "%s", message);
	ui->message_until = now + 2500;
}

void ui_sleep(app_ui_t *ui, bool explicit_request) {
	ui->sleep_pending = true;
	ui->force_sleep |= explicit_request;
	if (!ui->pressed) {
		ui->view.screen = SCREEN_OFF;
		ui->view.hold_percent = 0;
		ui->read_open = false;
		++ui->session;
		ui->sleep_pending = false;
		ui->dirty = true;
	}
}

void ui_open_read(app_ui_t *ui, bool ram) {
	ui_status(ui);
	ui->view.screen = SCREEN_READ;
	ui->view.ram = ram;
	ui->view.loading = true;
	ui->view.total = 0;
	ui->view.index = 0;
	ui->page = (app_read_page_t){0};
	ui->read_open = true;
}

static void select_record(app_ui_t *ui) {
	const bool cached = ui->page.ready && ui->view.index >= ui->page.first && ui->view.index - ui->page.first < ui->page.count;
	ui->view.loading = ui->view.total && !cached;
	if (cached)
		ui->view.record = ui->page.records[ui->view.index - ui->page.first];
	ui->dirty = true;
}

bool ui_input(app_ui_t *ui, ui_input_t input, uint64_t now, app_command_t *command) {
	ui->last_activity = now;
	if (input.kind == UI_PRESS) {
		ui->pressed = true;
		ui->pressed_at = now;
	}
	if (input.kind == UI_RELEASE || input.kind == UI_SHORT) {
		ui->pressed = false;
		ui->view.hold_percent = 0;
		ui->dirty = true;
		if (ui->sleep_pending) {
			ui->ignore_press = false;
			ui_sleep(ui, ui->force_sleep);
			return false;
		}
		if (ui->ignore_press) {
			ui->ignore_press = false;
			return false;
		}
	}
	if (input.kind == UI_WAKE || ui->view.screen == SCREEN_OFF) {
		ui_status(ui);
		ui->force_sleep = false;
		/* A raw wake level is not yet a debounced press. Encoder releases this
		 * guard even if the wake pulse disappears before PRESS is confirmed. */
		ui->ignore_press = ui->pressed || (input.kind == UI_WAKE && input.steps);
		return false;
	}
	if (ui->ignore_press)
		return false;
	if (input.kind == UI_PRESS && (ui->view.screen == SCREEN_READ || ui->view.screen == SCREEN_HELP || ui->view.screen == SCREEN_MESSAGE)) {
		ui_status(ui);
		ui->ignore_press = true;
		return false;
	}
	if (input.kind == UI_SHORT) {
		ui_status(ui);
		return false;
	}
	if (input.kind == UI_TURN && !ui->pressed) {
		switch (ui->view.screen) {
		case SCREEN_STATUS:
			ui->view.screen = SCREEN_MENU;
			break;
		case SCREEN_MENU:
			ui->view.menu = (ui->view.menu + (input.steps > 0 ? 1 : (int)ui_menu_count() - 1)) % ui_menu_count();
			break;
		case SCREEN_CONFIRM_ERASE:
			ui->view.confirm_delete = input.steps > 0;
			break;
		case SCREEN_READ:
			if (ui->view.total) {
				int64_t next = (int64_t)ui->view.index + input.steps;
				ui->view.index = next < 0 ? 0 : next >= ui->view.total ? ui->view.total - 1 : (uint32_t)next;
				select_record(ui);
			}
			break;
		default:
			break;
		}
		ui->dirty = true;
	}
	if (input.kind != UI_LONG || !ui->pressed)
		return false;
	ui->ignore_press = true;
	ui->view.hold_percent = 0;
	ui->dirty = true;
	if (ui->view.screen == SCREEN_CONFIRM_ERASE) {
		if (!ui->view.confirm_delete) {
			ui_status(ui);
			return false;
		}
		*command = (app_command_t){.kind = APP_ERASE, .local = true};
		return true;
	}
	if (ui->view.screen != SCREEN_MENU)
		return false;
	const app_command_kind_t selected = menu[ui->view.menu].command;
	if (selected == APP_ERASE) {
		ui->view.screen = SCREEN_CONFIRM_ERASE;
		ui->view.confirm_delete = false;
		return false;
	}
	*command = (app_command_t){.kind = selected, .local = true};
	return true;
}

void ui_tick(app_ui_t *ui, uint64_t now) {
	if (ui->view.screen == SCREEN_OFF)
		return;
	if (ui->view.screen == SCREEN_MESSAGE && now >= ui->message_until)
		ui_status(ui);
	if (!ui->pressed && now - ui->last_activity >= APP_UI_IDLE_MS) {
		ui_sleep(ui, false);
		return;
	}
	if (ui->pressed && !ui->ignore_press && (ui->view.screen == SCREEN_MENU || ui->view.screen == SCREEN_CONFIRM_ERASE)) {
		uint64_t percent = (now - ui->pressed_at) * 100U / APP_ENCODER_LONG_MS;
		if (percent > 100)
			percent = 100;
		/* Quantize redraws to avoid starving the shared I2C bus. */
		percent = percent / 10 * 10;
		if (ui->view.hold_percent != percent) {
			ui->view.hold_percent = (uint8_t)percent;
			ui->dirty = true;
		}
	}
}

bool ui_read_request(const app_ui_t *ui, flash_request_t *request) {
	if (ui->view.screen != SCREEN_READ || (!ui->read_open && !ui->view.loading))
		return false;
	*request = (flash_request_t){.operation = ui->read_open ? (ui->view.ram ? FLASH_VIEW_RAM : FLASH_VIEW_FLASH) : FLASH_VIEW_PAGE, .view_id = ui->session, .first = ui->view.index};
	return true;
}

void ui_read_result(app_ui_t *ui, const app_read_page_t *page, bool success, uint64_t now) {
	if (ui->view.screen != SCREEN_READ || page->view_id != ui->session)
		return;
	if (!success || page->changed) {
		ui_message(ui, page->changed ? "Archive changed" : "Read error", now);
		return;
	}
	if (ui->read_open) {
		ui->view.total = page->total;
		ui->view.index = page->total ? page->total - 1 : 0;
		ui->read_open = false;
	}
	ui->page = *page;
	select_record(ui);
}
