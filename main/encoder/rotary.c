#include "rotary.h"

int rotary_update(rotary_t *rotary, uint8_t levels, unsigned transitions) {
	static const int8_t direction[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
	levels &= 3;
	const unsigned changed = rotary->previous ^ levels;
	if (changed == 3)
		rotary->accumulated = 0;
	else
		rotary->accumulated += direction[rotary->previous * 4 + levels];
	rotary->previous = levels;
	if (rotary->accumulated >= (int)transitions) {
		rotary->accumulated = 0;
		return 1;
	}
	if (rotary->accumulated <= -(int)transitions) {
		rotary->accumulated = 0;
		return -1;
	}
	return 0;
}
