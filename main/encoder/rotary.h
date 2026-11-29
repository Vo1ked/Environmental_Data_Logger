#pragma once
#include <stdint.h>

typedef struct rotary_t {
	uint8_t previous;
	int8_t accumulated;
} rotary_t;
/* Invalid two-bit jumps reset partial motion; contact bounce cancels itself. */
int rotary_update(rotary_t *rotary, uint8_t levels, unsigned transitions);
