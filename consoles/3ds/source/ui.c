#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "text.h"
#include "ui_data.h"

#define NIGHT 0x101c22
#define PANEL 0x20333b
#define STEEL 0x386470
#define EMBER 0xa04f22
#define CREAM 0xfbeed3
#define MIST 0xa9c0c2
#define FAINT 0x7d979b
#define EMBLEM 132

static const struct { int x, y, width, height; } places[] = {
	[UI_PLAY] = {16, 20, 288, 92}, [UI_RETRY] = {16, 124, 138, 64}, [UI_EXIT] = {166, 124, 138, 64},
};

static bool active(const struct ui *ui, enum ui_button button)
{
	return ui->mood != UI_BUSY && (button != UI_RETRY || ui->can_retry);
}

int ui_top(struct canvas *canvas, const struct ui *ui)
{
	int x = (canvas->width - EMBLEM) / 2, y = 8, lit = EMBLEM * ui->glow / 100;
	screen_box(canvas, 0, 0, canvas->width, canvas->height, NIGHT);
	if (ui->mood == UI_BUSY) {
		screen_picture(canvas, x, y, on_pic, 0, lit);
		screen_picture(canvas, x, y, off_pic, lit, EMBLEM);
	} else {
		screen_picture(canvas, x, y, ui->mood == UI_LIT ? lit_pic : fail_pic, 0, EMBLEM);
	}
	y = screen_text(canvas, canvas->width / 2, 146, canvas->width - 32, title_font, CREAM, ui->title);
	return screen_text(canvas, canvas->width / 2, y + 2, canvas->width - 32, body_font, MIST, ui->detail);
}

static void button(struct canvas *canvas, const struct ui *ui, enum ui_button which, const char *label, const char *key)
{
	bool on = active(ui, which);
	int x = places[which].x, y = places[which].y, width = places[which].width, height = places[which].height;
	screen_box(canvas, x, y, width, height, on ? which == UI_PLAY ? EMBER : STEEL : PANEL);
	if (which == UI_PLAY && on && ui->opening) { /* it fills until the game opens */
		screen_box(canvas, x, y, width, height, STEEL);
		screen_box(canvas, x, y, width * ui->opening / 100, height, EMBER);
	}
	int top = y + (height - title_font[0] - body_font[0]) / 2;
	top = screen_text(canvas, x + width / 2, top, width, title_font, on ? CREAM : FAINT, label);
	screen_text(canvas, x + width / 2, top, width, body_font, on ? CREAM : FAINT, key);
}

void ui_bottom(struct canvas *canvas, const struct ui *ui)
{
	screen_box(canvas, 0, 0, canvas->width, canvas->height, NIGHT);
	button(canvas, ui, UI_PLAY, text(ui->opening ? T_OPENING : T_PLAY), "A");
	button(canvas, ui, UI_RETRY, text(T_RETRY), "X");
	button(canvas, ui, UI_EXIT, text(T_EXIT), "START");
	screen_text(canvas, canvas->width / 2, 206, canvas->width, body_font, FAINT, "Dusksync " VERSION);
}

enum ui_button ui_touch(const struct ui *ui, int x, int y)
{
	for (enum ui_button which = UI_PLAY; which <= UI_EXIT; which++)
		if (active(ui, which) && x >= places[which].x && x < places[which].x + places[which].width && y >= places[which].y &&
		    y < places[which].y + places[which].height)
			return which;
	return UI_NONE;
}

void ui_summary(char *out, int size, const char *summary)
{
	int quarters, rupees, name = 0;
	out[0] = 0;
	if (sscanf(summary, "%d %d %n", &quarters, &rupees, &name) != 2 || !name || !summary[name]) return;
	static const char *const parts[] = {"", ".25", ".5", ".75"};
	snprintf(out, size, "%d%s %s, %d %s. %s %s", quarters / 4, parts[quarters & 3], text(quarters == 4 ? T_HEART : T_HEARTS), rupees,
	         text(rupees == 1 ? T_RUPEE : T_RUPEES), text(T_SAVED_ON), summary + name);
}
