/* What the app shows: the emblem and the result above, the buttons below. */
#pragma once
#include <stdbool.h>

#include "screen.h"

enum ui_mood { UI_BUSY, UI_LIT, UI_FAIL };
enum ui_button { UI_NONE, UI_PLAY, UI_RETRY, UI_EXIT };

struct ui {
	enum ui_mood mood;
	int glow; /* how much of the wolf has color, from 0 to 100 */
	const char *title, *detail;
	int opening; /* how much of the wait before the game opens has passed, from 0 to 100 */
	bool can_retry;
};

int ui_top(struct canvas *canvas, const struct ui *ui); /* returns where the text ends */
void ui_bottom(struct canvas *canvas, const struct ui *ui);
enum ui_button ui_touch(const struct ui *ui, int x, int y);

/* "5 hearts, 300 rupees. Saved on Living room", or empty. */
void ui_summary(char *out, int size, const char *summary);
