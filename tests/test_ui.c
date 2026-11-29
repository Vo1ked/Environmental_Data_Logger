#undef NDEBUG
#include "encoder/rotary.h"
#include "uart/commands.h"
#include "ui/ui.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static app_command_t selected;
static bool input(app_ui_t *ui, ui_input_kind_t kind, int steps, uint64_t now) { return ui_input(ui, (ui_input_t){.kind = kind, .steps = steps}, now, &selected); }

static void select_menu(app_ui_t *ui, const char *label, uint64_t now) {
	ui_status(ui);
	input(ui, UI_TURN, 1, now);
	for (unsigned i = 0; strcmp(ui_menu_label(ui->view.menu), label) && i < ui_menu_count(); ++i)
		input(ui, UI_TURN, 1, now);
	assert(!strcmp(ui_menu_label(ui->view.menu), label));
}

static void test_gestures(void) {
	app_ui_t ui;
	ui_init(&ui, 0);
	ui_tick(&ui, 59999);
	assert(ui.view.screen == SCREEN_STATUS);
	ui_tick(&ui, 60000);
	assert(ui.view.screen == SCREEN_OFF);
	input(&ui, UI_TURN, 1, 60001);
	assert(ui.view.screen == SCREEN_STATUS);
	input(&ui, UI_TURN, 1, 60002);
	assert(ui.view.screen == SCREEN_MENU);
	select_menu(&ui, "read", 61000);
	input(&ui, UI_PRESS, 0, 61001);
	input(&ui, UI_TURN, 1, 61002);
	assert(!strcmp(ui_menu_label(ui.view.menu), "read"));
	ui_tick(&ui, 61501);
	assert(ui.view.hold_percent == 50);
	assert(input(&ui, UI_LONG, 0, 62001) && selected.kind == APP_READ);
	ui_open_read(&ui, false);
	assert(!input(&ui, UI_LONG, 0, 62500));
	input(&ui, UI_RELEASE, 0, 63000);
	assert(ui.view.screen == SCREEN_READ);
	input(&ui, UI_PRESS, 0, 64000);
	assert(ui.view.screen == SCREEN_STATUS);
	assert(!input(&ui, UI_LONG, 0, 65000));
	input(&ui, UI_RELEASE, 0, 65001);
	assert(ui.view.screen == SCREEN_STATUS);

	select_menu(&ui, "erase", 66000);
	input(&ui, UI_PRESS, 0, 66001);
	assert(!input(&ui, UI_LONG, 0, 67001));
	assert(ui.view.screen == SCREEN_CONFIRM_ERASE && !ui.view.confirm_delete);
	assert(!input(&ui, UI_LONG, 0, 68001));
	input(&ui, UI_RELEASE, 0, 69000);
	input(&ui, UI_SHORT, 0, 69500);
	assert(ui.view.screen == SCREEN_STATUS);
	select_menu(&ui, "erase", 70000);
	input(&ui, UI_PRESS, 0, 70001);
	input(&ui, UI_LONG, 0, 71001);
	input(&ui, UI_RELEASE, 0, 71002);
	input(&ui, UI_TURN, 1, 72000);
	input(&ui, UI_PRESS, 0, 73000);
	assert(input(&ui, UI_LONG, 0, 74000) && selected.kind == APP_ERASE);
	assert(!input(&ui, UI_LONG, 0, 75000));
	input(&ui, UI_RELEASE, 0, 75001);

	select_menu(&ui, "sleep", 76000);
	input(&ui, UI_PRESS, 0, 76001);
	assert(input(&ui, UI_LONG, 0, 77001) && selected.kind == APP_SLEEP);
	ui_sleep(&ui, true);
	assert(ui.view.screen != SCREEN_OFF && ui.sleep_pending);
	input(&ui, UI_RELEASE, 0, 78000);
	assert(ui.view.screen == SCREEN_OFF && ui.force_sleep);
	input(&ui, UI_WAKE, 1, 80000);
	assert(ui.view.screen == SCREEN_STATUS && !ui.force_sleep);
	input(&ui, UI_PRESS, 0, 80020);
	assert(!input(&ui, UI_LONG, 0, 81020));
	input(&ui, UI_RELEASE, 0, 82000);
	input(&ui, UI_TURN, 1, 82001);
	assert(ui.view.screen == SCREEN_MENU);
	ui_sleep(&ui, false);
	input(&ui, UI_WAKE, 1, 83000);
	assert(!ui.pressed && ui.ignore_press); /* Raw pulse vanished before debounce. */
	input(&ui, UI_RELEASE, 0, 83050);
	input(&ui, UI_TURN, 1, 83100);
	assert(ui.view.screen == SCREEN_MENU && !ui.ignore_press);
}

static void test_read_session(void) {
	app_ui_t ui;
	ui_init(&ui, 0);
	ui_open_read(&ui, true);
	flash_request_t request;
	assert(ui_read_request(&ui, &request) && request.operation == FLASH_VIEW_RAM);
	app_read_page_t page = {.view_id = request.view_id, .total = 10, .first = 8, .count = 2, .ready = true};
	page.records[1].timestamp = 12345;
	ui_read_result(&ui, &page, true, 1);
	assert(ui.view.index == 9 && ui.view.record.timestamp == 12345 && !ui.view.loading);
	input(&ui, UI_TURN, 10, 2);
	assert(ui.view.index == 9);
	input(&ui, UI_TURN, -10, 3);
	assert(ui.view.index == 0 && ui.view.loading);
	assert(ui_read_request(&ui, &request) && request.operation == FLASH_VIEW_PAGE && request.first == 0);
	ui_status(&ui);
	ui_open_read(&ui, false);
	ui_read_result(&ui, &page, true, 4);
	assert(ui.read_open && ui.view.total == 0); /* Late result from old session. */
	page.view_id = ui.session;
	page.changed = true;
	ui_read_result(&ui, &page, true, 5);
	assert(ui.view.screen == SCREEN_MESSAGE);
	ui_sleep(&ui, false);
	ui_message(&ui, "Saved", 6);
	assert(ui.view.screen == SCREEN_OFF);
}

static void test_rotary(void) {
	rotary_t rotary = {.previous = 3};
	const uint8_t clockwise[] = {1, 0, 2, 3};
	int steps = 0;
	for (unsigned i = 0; i < 4; ++i)
		steps += rotary_update(&rotary, clockwise[i], 4);
	assert(steps == 1);
	const uint8_t reverse_bounce[] = {2, 3, 2, 0, 1, 3};
	steps = 0;
	for (unsigned i = 0; i < 6; ++i)
		steps += rotary_update(&rotary, reverse_bounce[i], 4);
	assert(steps == -1);
	rotary_update(&rotary, 0, 4); /* Impossible two-bit jump. */
	assert(rotary.accumulated == 0);
}

static void test_commands(void) {
	const char *valid[] = {"sleep", "read RAM", "read ram", "read", "read 0 256"};
	const app_command_kind_t kinds[] = {APP_SLEEP, APP_READ_RAM, APP_READ_RAM, APP_READ, APP_READ};
	for (unsigned i = 0; i < 5; ++i) {
		char line[64];
		strcpy(line, valid[i]);
		assert(command_parse(line, &selected) && selected.kind == kinds[i] && !selected.local);
		if (i == 3)
			assert(selected.first == UINT32_MAX && selected.count == 16);
	}
	const char *invalid[] = {"sleep now", "read RAM 2", "read RAM 0 2", "read 0 0", "read 0 257", "read -1 2", "read 4294967295 1"};
	for (unsigned i = 0; i < 7; ++i) {
		char line[64];
		strcpy(line, invalid[i]);
		assert(!command_parse(line, &selected));
	}
}

int main(void) {
	test_gestures();
	test_read_session();
	test_rotary();
	test_commands();
	puts("UI, gestures, rotary and command parser: OK");
	return 0;
}
