/* What the Wii and 3DS apps say. In UTF-8, and only with letters of Latin-1. */
#pragma once

enum text {
	T_SAME, T_UPLOADED, T_DOWNLOADED, T_NEWER, T_NOTHING, T_CONFLICT, T_READ, T_WRITE, T_RECOVER, T_CUT, T_UNKNOWN,
	T_UNAUTHORIZED, T_REGION, T_NOT_SAVE, T_EMPTY, T_NO_CARD, T_CARD, T_CARD_FULL, T_LARGE, T_SERVER,
	T_CONFIG_MISSING, T_CONFIG_LINE, T_NETWORK, T_OFFLINE, T_NO_ANSWER, T_NO_NAME, T_UNTRUSTED,
	T_SYNCING, T_CONNECTING, T_CHOOSE, T_SAFE, T_OPENING, T_KEYS_WII, T_PLAY, T_RETRY, T_EXIT, T_HEART, T_HEARTS, T_RUPEE,
	T_RUPEES, T_SAVED_ON, T_NO_LOADER, T_MENU, T_NO_BACKGROUND, T_OPEN_AGAIN,
	T_COUNT
};

void text_language(const char *code); /* en, es; anything else is en */
const char *text(enum text id);
const char *text_plain(enum text id); /* without accents, for the text console of the Wii; valid until the next call */
enum text text_error(const char *code); /* from X-Dusksync-Error */
