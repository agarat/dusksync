#include "ui.h"

/* Televisions hide the edges: nothing gets nearer than 32 pixels to the sides or 24 to the top and bottom. */
const struct ui_layout ui_layout = {24, 232, 40, 434, {
	[UI_PLAY] = {32, 362, 264, 62, "A"}, [UI_RETRY] = {308, 362, 144, 62, "1"}, [UI_EXIT] = {464, 362, 144, 62, "HOME"},
}};
