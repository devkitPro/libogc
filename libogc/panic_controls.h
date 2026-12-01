/* SPDX-License-Identifier: Zlib */
#ifndef LIBOGC_PANIC_CONTROLS_H
#define LIBOGC_PANIC_CONTROLS_H

#include <stdbool.h>

#define PANIC_RESET_HOLD_TICKS 50
#define PANIC_AUTO_VIEW_TICKS 750

typedef struct {
	unsigned reset_hold;
	unsigned idle_ticks;
	bool manual_input;
} PanicControls;

typedef struct {
	bool show_other_view;
	bool reload;
} PanicControlAction;

/* Called once per 20 ms poll. RESET switches on release or reloads on hold. */
static inline PanicControlAction panicControlsPoll(PanicControls *state, bool reset, bool y, bool z)
{
	PanicControlAction action = { .show_other_view = y, .reload = z };
	if (reset || y || z) {
		state->manual_input = true;
	}
	if (reset) {
		if (state->reset_hold < PANIC_RESET_HOLD_TICKS) {
			state->reset_hold++;
		}
	} else {
		if (state->reset_hold && state->reset_hold < PANIC_RESET_HOLD_TICKS) {
			action.show_other_view = true;
		}
		state->reset_hold = 0;
	}
	if (state->reset_hold >= PANIC_RESET_HOLD_TICKS) {
		action.reload = true;
	}
	/* Wii mini has neither RESET nor GameCube ports. Cycle until the user
	 * interacts, giving every supported console access to both reports. */
	if (!state->manual_input && ++state->idle_ticks >= PANIC_AUTO_VIEW_TICKS) {
		state->idle_ticks = 0;
		action.show_other_view = true;
	}
	return action;
}

#endif
