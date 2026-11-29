#undef NDEBUG
#include "../main/storage/flash_log.c"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t memory[APP_ARCHIVE_DAYS * APP_DAY_SLOT_SIZE];
static const esp_partition_t partition = {.size = sizeof(memory), .erase_size = APP_FLASH_SECTOR_SIZE};
static unsigned reads;

const esp_partition_t *esp_partition_find_first(unsigned type, unsigned subtype, const char *label) {
	(void)type;
	(void)subtype;
	(void)label;
	return &partition;
}
esp_err_t esp_partition_read(const esp_partition_t *part, size_t offset, void *data, size_t size) {
	assert(part == &partition && offset + size <= sizeof(memory));
	memcpy(data, memory + offset, size);
	++reads;
	return ESP_OK;
}
esp_err_t esp_partition_write(const esp_partition_t *part, size_t offset, const void *data, size_t size) {
	assert(part == &partition && offset + size <= sizeof(memory));
	const uint8_t *bytes = data;
	for (size_t i = 0; i < size; ++i) {
		assert((memory[offset + i] & bytes[i]) == bytes[i]);
		memory[offset + i] &= bytes[i];
	}
	return ESP_OK;
}
esp_err_t esp_partition_erase_range(const esp_partition_t *part, size_t offset, size_t size) {
	assert(part == &partition && offset + size <= sizeof(memory));
	assert(offset % APP_FLASH_SECTOR_SIZE == 0 && size % APP_FLASH_SECTOR_SIZE == 0);
	memset(memory + offset, 0xff, size);
	return ESP_OK;
}

static app_record_t sample(unsigned i) { return (app_record_t){.timestamp = UINT64_C(23000) * 86400 + i * 30, .temperature = 2370, .humidity = 5160, .pressure = 735}; }
static void initialize(flash_state_t *state) {
	memset(memory, 0xff, sizeof(memory));
	*state = (flash_state_t){0};
	assert(scan(state));
}
static app_read_page_t fetch(flash_state_t *state, flash_operation_t operation, uint32_t id, uint32_t index) {
	app_read_page_t page;
	flash_request_t request = {.operation = operation, .view_id = id, .first = index};
	for (unsigned i = 0; i < 100; ++i) {
		const unsigned before = reads;
		assert(view_page(state, &request, &page));
		assert(reads - before <= 64);
		if (page.ready || page.changed)
			return page;
		request.operation = FLASH_VIEW_PAGE;
		request.first = operation == FLASH_VIEW_PAGE ? index : page.total - 1;
	}
	assert(!"Browse did not complete in bounded chunks");
	return page;
}

static void test_ram_snapshot(void) {
	flash_state_t state;
	initialize(&state);
	for (unsigned i = 0; i < 14; ++i) {
		const app_record_t record = sample(i);
		assert(append(&state, &record));
	}
	app_read_page_t page = fetch(&state, FLASH_VIEW_RAM, 10, 0);
	assert(page.total == 14 && page.first == 8 && page.count == 6);
	assert(page.records[5].timestamp == sample(13).timestamp);
	assert(commit(&state) && state.status.buffered == 0);
	const app_record_t next = sample(14);
	assert(append(&state, &next));
	assert(read_ram(NULL, &state));
	assert(state.status.buffered == 1); /* UART read must neither flush nor replace the snapshot. */
	page = fetch(&state, FLASH_VIEW_PAGE, 10, 0);
	assert(page.total == 14 && page.count == 8 && page.records[0].timestamp == sample(0).timestamp);
	assert(erase(&state));
	page = fetch(&state, FLASH_VIEW_PAGE, 10, 13);
	assert(page.total == 14 && page.records[5].timestamp == sample(13).timestamp);
	page = fetch(&state, FLASH_VIEW_RAM, 11, 0);
	assert(page.total == 0 && page.ready);
}

static void test_flash_bounds(void) {
	flash_state_t state;
	initialize(&state);
	app_read_page_t page = fetch(&state, FLASH_VIEW_FLASH, 1, 0);
	assert(page.total == 0 && page.ready);
	for (unsigned i = 0; i < 10; ++i) {
		const app_record_t record = sample(i);
		assert(append(&state, &record));
	}
	assert(commit(&state));
	page = fetch(&state, FLASH_VIEW_FLASH, 2, 0);
	assert(page.total == 10 && page.first == 8 && page.count == 2);
	for (unsigned i = 10; i < 15; ++i) {
		const app_record_t record = sample(i);
		assert(append(&state, &record));
	}
	assert(commit(&state));
	page = fetch(&state, FLASH_VIEW_PAGE, 2, 0);
	assert(page.total == 10 && page.count == 8);
	page = fetch(&state, FLASH_VIEW_PAGE, 2, 9);
	assert(page.total == 10 && page.count == 2 && page.records[1].timestamp == sample(9).timestamp);
	app_record_t tomorrow = sample(0);
	tomorrow.timestamp += 86400;
	assert(append(&state, &tomorrow));
	page = fetch(&state, FLASH_VIEW_PAGE, 2, 9);
	assert(page.changed); /* Rotation invalidates the frozen flash session. */
	assert(commit(&state));
	page = fetch(&state, FLASH_VIEW_FLASH, 3, 0);
	assert(page.total == 16 && page.count == 8 && page.records[7].timestamp == tomorrow.timestamp);
	assert(erase(&state));
	page = fetch(&state, FLASH_VIEW_PAGE, 3, 15);
	assert(page.changed);
}

static void test_corrupt_prefix(void) {
	flash_state_t state;
	initialize(&state);
	for (unsigned i = 0; i < 10; ++i) {
		const app_record_t record = sample(i);
		assert(append(&state, &record));
	}
	assert(commit(&state));
	const size_t offset = (unsigned)state.active * APP_DAY_SLOT_SIZE + APP_DAY_HEADER_SIZE;
	memmove(memory + offset + 70 * APP_RECORD_SIZE, memory + offset, 10 * APP_RECORD_SIZE);
	memset(memory + offset, 0, 70 * APP_RECORD_SIZE);
	assert(scan(&state) && state.status.records == 10 && state.status.invalid_records == 70);
	const unsigned before = reads;
	app_read_page_t page = fetch(&state, FLASH_VIEW_FLASH, 20, 0);
	assert(reads - before == 80);
	assert(page.first == 8 && page.count == 2 && page.records[1].timestamp == sample(9).timestamp);
}

int main(void) {
	test_ram_snapshot();
	test_flash_bounds();
	test_corrupt_prefix();
	puts("RAM snapshots, flash boundaries, rotation, CRC and read budgets: OK");
	return 0;
}
