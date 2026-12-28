/* Draws the screens of the 3DS, or with -DWII the one of the Wii, on a PC. ui check: every message fits. ui show mood glow opening title detail: a PPM, in English. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../consoles/common/ui.h"
#include "../consoles/common/text.h"

#ifdef WII
static uint8_t above[640 * 480 * 3];
static struct canvas top = {640, 480, above};
#define LIMIT ui_layout.buttons[UI_PLAY].y
#else
static uint8_t above[400 * 240 * 3], below[320 * 240 * 3];
static struct canvas top = {400, 240, above}, bottom = {320, 240, below};
#define LIMIT 240
#endif

static void fits(const char *title, const char *detail)
{
	struct ui ui = {.mood = UI_FAIL, .title = title, .detail = detail};
	int end = ui_status(&top, &ui);
	if (end > LIMIT) printf("%d: %s / %s\n", end, title, detail);
}

int main(int argc, char **argv)
{
	char out[160];
	if (!strcmp(argv[1], "show")) {
		struct ui ui = {atoi(argv[2]), atoi(argv[3]), argv[5], argv[6], atoi(argv[4]), true};
		text_language("en");
		ui_clear(&top);
		ui_status(&top, &ui);
#ifdef WII
		ui_buttons(&top, &ui);
		printf("P6 640 480 255\n");
		fwrite(above, 1, sizeof(above), stdout);
#else
		ui_clear(&bottom);
		ui_buttons(&bottom, &ui);
		printf("P6 400 480 255\n");
		fwrite(above, 1, sizeof(above), stdout);
		for (int y = 0; y < 240; y++) {
			static const uint8_t side[40 * 3];
			fwrite(side, 1, sizeof(side), stdout);
			fwrite(below + y * 320 * 3, 1, 320 * 3, stdout);
			fwrite(side, 1, sizeof(side), stdout);
		}
#endif
		return 0;
	}
	for (int language = 0; language < 2; language++) {
		text_language(language ? "es" : "en");
		for (int id = T_SAME; id <= T_NO_BACKGROUND; id++) {
#ifndef WII
			if (id == T_NO_CARD) continue; /* only the Wii has cards */
#endif
			fits(text(id), text(id == T_CONFLICT ? T_CHOOSE : T_SAFE));
		}
	}
	ui_summary(out, sizeof(out), "20 300 2DS XL");
	assert(!strcmp(out, "5 corazones, 300 rupias. Guardada en 2DS XL"));
	ui_summary(out, sizeof(out), "4 1 a");
	assert(!strcmp(out, "1 corazón, 1 rupia. Guardada en a"));
	ui_summary(out, sizeof(out), "19 0 a b");
	assert(!strcmp(out, "4.75 corazones, 0 rupias. Guardada en a b"));
	const char *const bad[] = {"", "x", "20", "20 300", "20 300 "};
	for (int i = 0; i < 5; i++) {
		ui_summary(out, sizeof(out), bad[i]);
		assert(!*out);
	}
	char name[300];
	memset(name, 'W', sizeof(name) - 1), name[299] = 0;
	fits(text(T_CONFLICT), name); /* a word that does not fit is cut at the edges, never written outside */
	fits("\xc3", "\xe6\x97\xa5\xe6 \xff");
#ifndef WII
	struct ui ui = {.mood = UI_LIT, .can_retry = false};
	assert(ui_touch(&ui, 160, 60) == UI_PLAY && ui_touch(&ui, 80, 150) == UI_NONE && ui_touch(&ui, 300, 180) == UI_EXIT);
	assert(ui_touch(&ui, 160, 230) == UI_NONE);
	ui.mood = UI_BUSY;
	assert(ui_touch(&ui, 160, 60) == UI_NONE);
#endif
	return argc < 1;
}
