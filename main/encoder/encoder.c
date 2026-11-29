#include "encoder.h"
#include "app.h"
#include "driver/gpio.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "rotary.h"
#include "volk_core/input/button_esp.h"
#include "volk_core/input/long_press_button_config.h"

typedef struct encoder_edge_t {
	uint32_t time;
	uint8_t levels;
} encoder_edge_t;
static struct {
	button_state_machine_t button;
	button_state_context_t button_context;
	button_esp_context_t hardware;
	QueueHandle_t edges;
	portMUX_TYPE lock;
	bool overflow, ready, wake_pending, sleep_armed, wake_button;
	uint8_t sleep_levels;
	rotary_t rotary;
	uint64_t suppress_until;
	uint32_t last_step;
	encoder_callback_t callback;
	void *context;
	logger_t *logger;
	bool a_handler, b_handler;
} encoder;

static void disable_capture(void) {
	encoder.ready = false;
	if (encoder.a_handler)
		(void)gpio_intr_disable(CONFIG_EDL_ENCODER_A_GPIO);
	if (encoder.b_handler)
		(void)gpio_intr_disable(CONFIG_EDL_ENCODER_B_GPIO);
	if (encoder.button.initialized && button_state_machine_stop(&encoder.button) != BUTTON_RESULT_OK)
		logger_error(encoder.logger, "encoder", "Cannot stop button capture");
	/* Keep ISR contexts and the queue alive even if interrupt shutdown failed. */
}

static bool initialization_failed(const char *message) {
	logger_error(encoder.logger, "encoder", message);
	disable_capture();
	return false;
}

static uint8_t levels(void) { return (gpio_get_level(CONFIG_EDL_ENCODER_A_GPIO) << 1) | gpio_get_level(CONFIG_EDL_ENCODER_B_GPIO); }

static void rotation_isr(void *argument) {
	(void)argument;
	const encoder_edge_t edge = {.time = (uint32_t)(esp_timer_get_time() / 1000), .levels = levels()};
	BaseType_t wake = pdFALSE;
	if (xQueueSendFromISR(encoder.edges, &edge, &wake) != pdTRUE) {
		portENTER_CRITICAL_ISR(&encoder.lock);
		encoder.overflow = true;
		portEXIT_CRITICAL_ISR(&encoder.lock);
	}
	if (wake)
		portYIELD_FROM_ISR();
}

static void button_event(void *context, button_state_machine_t *button, button_event_id_t event) {
	(void)context;
	(void)button;
	ui_input_t input = {0};
	switch (event) {
	case BUTTON_EVENT_PRESSED:
		input.kind = UI_PRESS;
		break;
	case BUTTON_EVENT_SHORT_PRESS:
		input.kind = UI_SHORT;
		break;
	case BUTTON_EVENT_LONG_PRESS:
		input.kind = UI_LONG;
		break;
	case BUTTON_EVENT_RELEASED:
		input.kind = UI_RELEASE;
		break;
	default:
		return;
	}
	if (input.kind == UI_RELEASE || input.kind == UI_SHORT) {
		encoder.wake_button = false;
		encoder.suppress_until = app_now_ms() + 50;
		encoder.last_step = 0;
	}
	encoder.callback(encoder.context, input);
}

bool encoder_init(logger_t *logger, encoder_callback_t callback, void *context) {
	encoder.logger = logger;
	if (!logger || !logger->initialized)
		return false;
	if (!callback)
		return initialization_failed("Input callback is missing");
	encoder.lock = (portMUX_TYPE)portMUX_INITIALIZER_UNLOCKED;
	encoder.callback = callback;
	encoder.context = context;
	encoder.edges = xQueueCreate(64, sizeof(encoder_edge_t));
	if (!encoder.edges)
		return initialization_failed("Cannot allocate rotation edge queue");
	const gpio_config_t pins = {
		.pin_bit_mask = (UINT64_C(1) << CONFIG_EDL_ENCODER_A_GPIO) | (UINT64_C(1) << CONFIG_EDL_ENCODER_B_GPIO), 
		.mode = GPIO_MODE_INPUT, 
		.pull_up_en = GPIO_PULLUP_ENABLE, 
		.intr_type = GPIO_INTR_ANYEDGE};
	if (gpio_config(&pins) != ESP_OK)
		return initialization_failed("Cannot configure A/B GPIO");
	encoder.button_context = button_state_context_default_configuration();
	encoder.button_context.pressed_level = 0;
	encoder.button_context.debounce_milliseconds = CONFIG_EDL_ENCODER_DEBOUNCE_MS;
	encoder.button_context.long_press_milliseconds = APP_ENCODER_LONG_MS;
	button_state_machine_config_t config = button_state_machine_default_configuration(
		button_esp_create(&encoder.hardware, CONFIG_EDL_ENCODER_SW_GPIO),
		 &encoder.button_context);
	config.pull_mode = GPIO_PULL_UP;
	config.graph = long_press_button_config_create();
	config.logger = logger;
	config.enable_logs = true;
	config.event_subscription.callback = button_event;
	if (button_state_machine_init(&encoder.button, &config) != BUTTON_RESULT_OK)
		return initialization_failed("Cannot initialize button state machine");
	if (button_state_machine_start(&encoder.button) != BUTTON_RESULT_OK)
		return initialization_failed("Cannot start button capture");
	encoder.rotary.previous = levels();
	if (gpio_isr_handler_add(CONFIG_EDL_ENCODER_A_GPIO, rotation_isr, NULL) != ESP_OK)
		return initialization_failed("Cannot register A GPIO interrupt");
	encoder.a_handler = true;
	if (gpio_isr_handler_add(CONFIG_EDL_ENCODER_B_GPIO, rotation_isr, NULL) != ESP_OK)
		return initialization_failed("Cannot register B GPIO interrupt");
	encoder.b_handler = true;
	encoder.ready = true;
	logger_log(logger, "encoder", "Input initialized");
	return true;
}

void encoder_poll(bool screen_off) {
	if (!encoder.ready)
		return;
	const uint64_t now = app_now_ms();
	if (screen_off && (uxQueueMessagesWaiting(encoder.edges) || !gpio_get_level(CONFIG_EDL_ENCODER_SW_GPIO))) {
		encoder.wake_pending = true;
		encoder.suppress_until = now + 50;
	}
	if (encoder.wake_pending) {
		encoder.wake_pending = false;
		encoder.wake_button = !gpio_get_level(CONFIG_EDL_ENCODER_SW_GPIO);
		encoder.callback(encoder.context, (ui_input_t){.kind = UI_WAKE, .steps = encoder.wake_button});
	}
	if (button_state_machine_tick(&encoder.button) != BUTTON_RESULT_OK) {
		/* A saturated edge queue cancels the gesture; never invent a long press. */
		logger_warning(encoder.logger, "encoder", "Button input failed; canceling gesture and restarting capture");
		const bool recovered = button_state_machine_stop(&encoder.button) == BUTTON_RESULT_OK 
		&& button_state_machine_start(&encoder.button) == BUTTON_RESULT_OK;
		encoder.callback(encoder.context, (ui_input_t){.kind = UI_RELEASE});
		encoder.wake_button = !gpio_get_level(CONFIG_EDL_ENCODER_SW_GPIO);
		encoder.suppress_until = now + 50;
		encoder.callback(encoder.context, (ui_input_t){.kind = UI_WAKE, .steps = encoder.wake_button});
		if (!recovered) {
			logger_error(encoder.logger, "encoder", "Button recovery failed; input and Light Sleep disabled");
			disable_capture();
			return;
		}
	}
	if (encoder.wake_button && now >= encoder.suppress_until 
		&& gpio_get_level(CONFIG_EDL_ENCODER_SW_GPIO) 
		&& !button_state_machine_is_pressed(&encoder.button) 
		&& !button_state_machine_is_raw_pressed(&encoder.button)) {
		encoder.wake_button = false;
		encoder.callback(encoder.context, (ui_input_t){.kind = UI_RELEASE});
	}
	portENTER_CRITICAL(&encoder.lock);
	const bool overflow = encoder.overflow;
	encoder.overflow = false;
	portEXIT_CRITICAL(&encoder.lock);
	if (overflow) {
		logger_warning(encoder.logger, "encoder", "Rotation edge queue overflow; partial movement discarded");
		xQueueReset(encoder.edges);
		encoder.rotary = (rotary_t){.previous = levels()};
	}
	encoder_edge_t edge;
	for (unsigned i = 0; i < 64 && xQueueReceive(encoder.edges, &edge, 0) == pdTRUE; ++i) {
		if (now < encoder.suppress_until) {
			encoder.rotary = (rotary_t){.previous = edge.levels};
			encoder.suppress_until = now + 50;
			continue;
		}
		int step = rotary_update(&encoder.rotary, edge.levels, CONFIG_EDL_ENCODER_STEPS);
#ifdef CONFIG_EDL_ENCODER_REVERSE
		step = -step;
#endif
		if (step) {
			const int multiplier = encoder.last_step && (uint32_t)(edge.time - encoder.last_step) < 80 ? 10 : 1;
			encoder.last_step = edge.time;
			encoder.callback(encoder.context, (ui_input_t){.kind = UI_TURN, .steps = step * multiplier});
		}
	}
}

static bool button_edges_pending(void) {
	portENTER_CRITICAL(&encoder.hardware.lock);
	const bool button_pending = encoder.hardware.edges.count != 0 || encoder.hardware.edges.overflow;
	portEXIT_CRITICAL(&encoder.hardware.lock);
	return button_pending;
}

bool encoder_prepare_sleep(void) {
	if (!encoder.ready || !gpio_get_level(CONFIG_EDL_ENCODER_SW_GPIO) || uxQueueMessagesWaiting(encoder.edges))
		return false;
	if (button_edges_pending() 
	|| button_state_machine_is_pressed(&encoder.button) 
	|| button_state_machine_is_raw_pressed(&encoder.button))
		return false;
	const uint8_t before = levels();
	encoder.sleep_levels = before;
	encoder.sleep_armed = true;
	const int pins[] = {CONFIG_EDL_ENCODER_A_GPIO, CONFIG_EDL_ENCODER_B_GPIO, CONFIG_EDL_ENCODER_SW_GPIO};
	/* GPIO wakeup changes the normal interrupt type to LEVEL. Disable ISR
	 * delivery until ANYEDGE is restored to prevent an interrupt storm. */
	for (unsigned i = 0; i < 3; ++i) {
		if (gpio_intr_disable(pins[i]) != ESP_OK) {
			logger_error(encoder.logger, "encoder", "Cannot suspend GPIO interrupts for sleep");
			encoder_resume(false);
			return false;
		}
	}
	for (unsigned i = 0; i < 3; ++i) {
		const bool high = i == 0 ? before & 2 : i == 1 ? before & 1 : true;
		if (gpio_wakeup_enable(pins[i], high ? GPIO_INTR_LOW_LEVEL : GPIO_INTR_HIGH_LEVEL) != ESP_OK) {
			logger_error(encoder.logger, "encoder", "Cannot configure GPIO wakeup level");
			encoder_resume(false);
			return false;
		}
	}
	if (esp_sleep_enable_gpio_wakeup() != ESP_OK) {
		logger_error(encoder.logger, "encoder", "Cannot enable GPIO wakeup");
		encoder_resume(false);
		return false;
	}
	if (before != levels() 
	|| !gpio_get_level(CONFIG_EDL_ENCODER_SW_GPIO) 
	|| uxQueueMessagesWaiting(encoder.edges) 
	|| button_edges_pending()) {
		encoder_resume(false);
		return false;
	}
	return true;
}

void encoder_resume(bool gpio_wakeup) {
	gpio_wakeup |= encoder.sleep_armed && (levels() != encoder.sleep_levels || !gpio_get_level(CONFIG_EDL_ENCODER_SW_GPIO));
	encoder.sleep_armed = false;
	bool restored = true;
	const int pins[] = {CONFIG_EDL_ENCODER_A_GPIO, CONFIG_EDL_ENCODER_B_GPIO, CONFIG_EDL_ENCODER_SW_GPIO};
	for (unsigned i = 0; i < 3; ++i)
		if (gpio_wakeup_disable(pins[i]) != ESP_OK)
			restored = false;
	/* Source may not have been enabled if preparing sleep failed partway. */
	(void)esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
	for (unsigned i = 0; i < 3; ++i) {
		if (gpio_set_intr_type(pins[i], GPIO_INTR_ANYEDGE) != ESP_OK || gpio_intr_enable(pins[i]) != ESP_OK)
			restored = false;
	}
	if (!restored) {
		logger_error(encoder.logger, "encoder", "Cannot restore GPIO capture after sleep; input and Light Sleep disabled");
		disable_capture();
		return;
	}
	if (gpio_wakeup) {
		encoder.wake_pending = true;
		encoder.suppress_until = app_now_ms() + 50;
		encoder.last_step = 0;
	}
}
