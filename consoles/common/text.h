/* What the Wii and 3DS apps say. ASCII only: their consoles have no accented letters. */
#pragma once

enum text {
	T_SAME, T_UPLOADED, T_DOWNLOADED, T_NEWER, T_NOTHING, T_CONFLICT, T_READ, T_WRITE, T_RECOVER, T_CUT, T_UNKNOWN,
	T_UNAUTHORIZED, T_REGION, T_NOT_SAVE, T_EMPTY, T_NO_CARD, T_CARD, T_CARD_FULL, T_LARGE, T_SERVER,
	T_CONFIG_MISSING, T_CONFIG_LINE, T_NETWORK, T_OFFLINE, T_NO_ANSWER, T_NO_NAME, T_UNTRUSTED,
	T_SYNCING, T_CONNECTING, T_CHOOSE, T_SAFE, T_OPENING, T_KEYS_WII, T_KEYS_3DS, T_NO_LOADER, T_MENU, T_NO_BACKGROUND,
	T_COUNT
};

void text_language(const char *code); /* en, es; anything else is en */
const char *text(enum text id);
enum text text_error(const char *code); /* from X-Dusksync-Error */
