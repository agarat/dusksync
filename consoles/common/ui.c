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

static bool active(const struct ui *ui, enum ui_button button)
{
	return ui->mood != UI_BUSY && (button != UI_RETRY || ui->can_retry);
}

void ui_clear(struct canvas *canvas)
{
	screen_box(canvas, 0, 0, canvas->width, canvas->height, NIGHT);
}

int ui_status(struct canvas *canvas, const struct ui *ui)
{
	int size = on_pic[0] | on_pic[1] << 8, x = (canvas->width - size) / 2, y = ui_layout.emblem_y, lit = size * ui->glow / 100;
	int width = canvas->width - 2 * ui_layout.margin;
	if (ui->mood == UI_BUSY) {
		screen_picture(canvas, x, y, on_pic, 0, lit);
		screen_picture(canvas, x, y, off_pic, lit, size);
	} else {
		screen_picture(canvas, x, y, ui->mood == UI_LIT ? lit_pic : fail_pic, 0, size);
	}
	y = screen_text(canvas, canvas->width / 2, ui_layout.text_y, width, title_font, CREAM, ui->title);
	return screen_text(canvas, canvas->width / 2, y + 2, width, body_font, MIST, ui->detail);
}

static void button(struct canvas *canvas, const struct ui *ui, enum ui_button which, const char *label)
{
	bool on = active(ui, which);
	int x = ui_layout.buttons[which].x, y = ui_layout.buttons[which].y;
	int width = ui_layout.buttons[which].width, height = ui_layout.buttons[which].height;
	screen_box(canvas, x, y, width, height, on ? which == UI_PLAY ? EMBER : STEEL : PANEL);
	if (which == UI_PLAY && on && ui->opening) { /* it fills until the game opens */
		screen_box(canvas, x, y, width, height, STEEL);
		screen_box(canvas, x, y, width * ui->opening / 100, height, EMBER);
	}
	int top = y + (height - title_font[0] - body_font[0]) / 2;
	top = screen_text(canvas, x + width / 2, top, width, title_font, on ? CREAM : FAINT, label);
	screen_text(canvas, x + width / 2, top, width, body_font, on ? CREAM : FAINT, ui_layout.buttons[which].key);
}

void ui_buttons(struct canvas *canvas, const struct ui *ui)
{
	button(canvas, ui, UI_PLAY, text(ui->opening ? T_OPENING : T_PLAY));
	button(canvas, ui, UI_RETRY, text(T_RETRY));
	button(canvas, ui, UI_EXIT, text(T_EXIT));
	screen_text(canvas, canvas->width / 2, ui_layout.version_y, canvas->width, body_font, FAINT, "Dusksync " VERSION);
}

enum ui_button ui_touch(const struct ui *ui, int x, int y)
{
	for (enum ui_button which = UI_PLAY; which <= UI_EXIT; which++)
		if (active(ui, which) && x >= ui_layout.buttons[which].x && x < ui_layout.buttons[which].x + ui_layout.buttons[which].width &&
		    y >= ui_layout.buttons[which].y && y < ui_layout.buttons[which].y + ui_layout.buttons[which].height)
			return which;
	return UI_NONE;
}

int ui_glow(int milliseconds)
{
	return 90 * milliseconds / (milliseconds + 1200);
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
