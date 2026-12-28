#include "screen.h"

#include <stdbool.h>
#include <string.h>

#define LETTERS 224 /* Latin-1, from the space on */

static uint8_t *pixel(struct canvas *canvas, int x, int y)
{
	return x < 0 || y < 0 || x >= canvas->width || y >= canvas->height ? NULL : canvas->rgb + (y * canvas->width + x) * 3;
}

static void blend(uint8_t *to, uint32_t color, int opacity)
{
	if (!to) return;
	for (int i = 0; i < 3; i++) to[i] += ((int)(color >> (16 - 8 * i) & 0xFF) - to[i]) * opacity / 255;
}

void screen_box(struct canvas *canvas, int x, int y, int width, int height, uint32_t color)
{
	for (int row = y; row < y + height; row++)
		for (int column = x; column < x + width; column++) {
			uint8_t *out = pixel(canvas, column, row);
			if (out) out[0] = color >> 16, out[1] = color >> 8, out[2] = color;
		}
}

void screen_picture(struct canvas *canvas, int x, int y, const uint8_t *picture, int from, int to)
{
	int width = picture[0] | picture[1] << 8, height = picture[2] | picture[3] << 8;
	for (int row = 0; row < height; row++)
		for (int column = from; column < to && column < width; column++) {
			uint8_t *out = pixel(canvas, x + column, y + row);
			if (out) memcpy(out, picture + 4 + (row * width + column) * 3, 3);
		}
}

/* The next letter, counted from the space. What the font does not have is a question mark. */
static int letter(const char **text)
{
	const uint8_t *from = (const uint8_t *)*text;
	int code = *from++;
	if (code >= 0x80) {
		int first = code;
		for (code = first & 0x1F; (*from & 0xC0) == 0x80; from++) code = code << 6 | (*from & 0x3F);
		if (first >= 0xE0) code = '?';
	}
	*text = (const char *)from;
	return code == '\n' ? 0 : code < 32 || code > 255 ? '?' - 32 : code - 32;
}

static int measure(const uint8_t *font, const char *text, const char *end)
{
	int width = 0;
	while (text < end) width += font[1 + letter(&text)];
	return width;
}

int screen_text(struct canvas *canvas, int x, int y, int width, const uint8_t *font, uint32_t color, const char *text)
{
	int height = font[0];
	while (*text) {
		const char *end = text;
		for (const char *word = text; *word;) { /* as many words as fit, or one */
			word += strspn(word, " \n");
			word += strcspn(word, " \n");
			if (end != text && measure(font, text, word) > width) break;
			end = word;
		}
		int at = x - measure(font, text, end) / 2;
		while (text < end) {
			int which = letter(&text), wide = font[1 + which];
			const uint8_t *from = font + 1 + LETTERS;
			for (int i = 0; i < which; i++) from += font[1 + i] * height;
			for (int i = 0; i < wide * height; i++)
				if (from[i]) blend(pixel(canvas, at + i % wide, y + i / wide), color, from[i]);
			at += wide;
		}
		text += strspn(text, " \n");
		y += height;
	}
	return y;
}
