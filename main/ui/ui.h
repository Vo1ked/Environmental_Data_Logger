#pragma once
#include "app_types.h"

typedef enum ui_input_kind_t { UI_TURN, UI_PRESS, UI_SHORT, UI_LONG, UI_RELEASE, UI_WAKE } ui_input_kind_t;
typedef struct ui_input_t {
	ui_input_kind_t kind;
	int steps;
} ui_input_t;

typedef struct app_ui_t {
	app_ui_view_t view;
	app_read_page_t page;
	uint64_t last_activity, pressed_at, message_until;
	uint32_t session;
	bool dirty, pressed, ignore_press, sleep_pending, force_sleep, read_open;
} app_ui_t;

void ui_init(app_ui_t *ui, uint64_t now);
bool ui_input(app_ui_t *ui, ui_input_t input, uint64_t now, app_command_t *command);
void ui_tick(app_ui_t *ui, uint64_t now);
void ui_status(app_ui_t *ui);
void ui_message(app_ui_t *ui, const char *message, uint64_t now);
void ui_sleep(app_ui_t *ui, bool explicit_request);
void ui_open_read(app_ui_t *ui, bool ram);
bool ui_read_request(const app_ui_t *ui, flash_request_t *request);
void ui_read_result(app_ui_t *ui, const app_read_page_t *page, bool success, uint64_t now);
const char *ui_menu_label(unsigned index);
unsigned ui_menu_count(void);
