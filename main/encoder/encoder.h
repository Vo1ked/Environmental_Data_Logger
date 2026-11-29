#pragma once
#include "ui/ui.h"
#include "volk_core/system/logger.h"

typedef void (*encoder_callback_t)(void *context, ui_input_t input);
/* Manager owns this module. ISRs only capture edges; callbacks run in Manager. */
/* Initialize once. Register the encoder/button logger tags before starting tasks.
 * Errors are reported through logger; false leaves input and GPIO sleep disabled. */
bool encoder_init(logger_t *logger, encoder_callback_t callback, void *context);
void encoder_poll(bool screen_off);
bool encoder_prepare_sleep(void);
void encoder_resume(bool gpio_wakeup);
