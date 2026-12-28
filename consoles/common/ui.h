/* What the 3DS and Wii apps show: the emblem, the result, and the buttons. */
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

/* Each console has its own, in layout.c, and its own pictures and letters, in ui/. */
extern const struct ui_layout {
	int emblem_y, text_y, margin, version_y;
	struct { int x, y, width, height; const char *key; } buttons[4];
} ui_layout;

void ui_clear(struct canvas *canvas);
int ui_status(struct canvas *canvas, const struct ui *ui); /* returns where the text ends */
void ui_buttons(struct canvas *canvas, const struct ui *ui);
enum ui_button ui_touch(const struct ui *ui, int x, int y);

int ui_glow(int milliseconds); /* while there is no answer: slower and slower */

/* "5 hearts, 300 rupees. Saved on Living room", or empty. */
void ui_summary(char *out, int size, const char *summary);
