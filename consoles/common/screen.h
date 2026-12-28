/* Draws on a picture in memory, so that the screens can also be seen and checked on a PC. */
#pragma once
#include <stdint.h>

struct canvas {
	int width, height;
	uint8_t *rgb;
};

void screen_box(struct canvas *canvas, int x, int y, int width, int height, uint32_t color); /* 0xRRGGBB */

/* Columns from..to of a .pic file of art/draw.py, with its corner at x, y. */
void screen_picture(struct canvas *canvas, int x, int y, const uint8_t *picture, int from, int to);

/* UTF-8 text centered on x and split in lines of at most width, with a .font file of art/draw.py. Returns where it ends. */
int screen_text(struct canvas *canvas, int x, int y, int width, const uint8_t *font, uint32_t color, const char *text);
