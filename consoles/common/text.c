#include "text.h"

#include <stddef.h>
#include <string.h>

static const char *const texts[T_COUNT][2] = {
	[T_SAME] = {"The save is up to date", "La partida ya está al día"},
	[T_UPLOADED] = {"Save uploaded", "Partida subida"},
	[T_DOWNLOADED] = {"New save downloaded", "Partida nueva descargada"},
	[T_NEWER] = {"There is a newer save. Open Dusksync to get it", "Hay una partida más nueva. Abre Dusksync para bajarla"},
	[T_NOTHING] = {"There are no saves yet", "Todavía no hay ninguna partida"},
	[T_CONFLICT] = {"This save and the one on the server changed separately",
	                "Esta partida y la del servidor cambiaron por separado"},
	[T_READ] = {"The save could not be read or has another format", "No se pudo leer la partida o tiene otro formato"},
	[T_WRITE] = {"The new save could not be written to the card", "No se pudo escribir la partida nueva en la tarjeta"},
	[T_RECOVER] = {"An interrupted save could not be recovered", "No se pudo recuperar una partida interrumpida"},
	[T_CUT] = {"The server's answer was incomplete", "La respuesta del servidor llegó incompleta"},
	[T_UNKNOWN] = {"That address does not answer like Dusksync", "Esa dirección no responde como Dusksync"},
	[T_UNAUTHORIZED] = {"The server does not accept the key in config.ini", "El servidor no acepta la clave de config.ini"},
	[T_REGION] = {"The save is from another region", "La partida es de otra región"},
	[T_NOT_SAVE] = {"That file is not a Twilight Princess save", "Ese archivo no es una partida de Twilight Princess"},
	[T_EMPTY] = {"The save is empty or damaged", "La partida está vacía o dañada"},
	[T_NO_CARD] = {"There is no memory card yet. Open the game once with\nNintendont, save, and try again",
	               "Todavía no hay memory card. Abre el juego una vez con\nNintendont, guarda y reintenta"},
	[T_CARD] = {"The memory card is damaged", "La memory card está dañada"},
	[T_CARD_FULL] = {"The memory card has no room for the save", "La memory card no tiene espacio para la partida"},
	[T_LARGE] = {"The memory card is too large; the limit is 8 MB", "La memory card es muy grande; el límite es 8 MB"},
	[T_SERVER] = {"The server could not do it", "El servidor no pudo hacerlo"},
	[T_CONFIG_MISSING] = {"config.ini is missing, or lacks server or key", "Falta config.ini, o le falta server o key"},
	[T_CONFIG_LINE] = {"config.ini has a mistake on line %d", "config.ini tiene un error en la línea %d"},
	[T_NETWORK] = {"The network could not start", "No se pudo iniciar la red"},
	[T_OFFLINE] = {"No Wi-Fi connection", "Sin conexión Wi-Fi"},
	[T_NO_ANSWER] = {"The server does not answer", "El servidor no responde"},
	[T_NO_NAME] = {"The server's name was not found", "No se encontró el nombre del servidor"},
	[T_UNTRUSTED] = {"The server's certificate is not valid", "El certificado del servidor no es válido"},
	[T_SYNCING] = {"Syncing...", "Sincronizando..."},
	[T_CONNECTING] = {"Connecting to Wi-Fi... (B: skip)", "Conectando al Wi-Fi... (B: saltar)"},
	[T_CHOOSE] = {"Choose which one to use on the server's page,\nthen try again.",
	              "Elige cuál usar en la página del servidor\ny luego reintenta."},
	[T_SAFE] = {"Your save was not changed. You can play with it.", "Tu partida sigue igual. Puedes jugar con ella."},
	[T_OPENING] = {"Opening the game...", "Abriendo el juego..."},
	[T_KEYS_WII] = {"A: play    HOME or START: exit    1 or X: retry", "A: jugar    HOME o START: salir    1 o X: reintentar"},
	[T_PLAY] = {"Play", "Jugar"},
	[T_RETRY] = {"Retry", "Reintentar"},
	[T_EXIT] = {"Exit", "Salir"},
	[T_HEART] = {"heart", "corazón"},
	[T_HEARTS] = {"hearts", "corazones"},
	[T_RUPEE] = {"rupee", "rupia"},
	[T_RUPEES] = {"rupees", "rupias"},
	[T_SAVED_ON] = {"Saved on", "Guardada en"},
	[T_NO_LOADER] = {"Nintendont could not be opened", "No se pudo abrir Nintendont"},
	[T_MENU] = {"Choose the game in Nintendont's menu.", "Elige el juego en el menú de Nintendont."},
	[T_NO_BACKGROUND] = {"Automatic upload could not start", "No se pudo encender la subida automática"},
	[T_OPEN_AGAIN] = {"Open this app again after playing.", "Abre esta app otra vez después de jugar."},
};

static int language;

void text_language(const char *code)
{
	language = !strcmp(code, "es");
}

const char *text(enum text id)
{
	return texts[id][language];
}

const char *text_plain(enum text id)
{
	static char plain[160];
	size_t len = 0;
	for (const unsigned char *from = (const unsigned char *)text(id); *from && len < sizeof(plain) - 1; from++) {
		if (*from < 0x80) plain[len++] = *from;
		else if (*from >= 0xC0) continue; /* the first of two bytes, always 0xC3 here */
		else plain[len++] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"[*from & 0x3F];
	}
	plain[len] = 0;
	return plain;
}

enum text text_error(const char *code)
{
	static const struct { const char *code; enum text id; } errors[] = {
		{"unauthorized", T_UNAUTHORIZED}, {"wrong_region", T_REGION}, {"not_a_save", T_NOT_SAVE}, {"save_damaged", T_EMPTY},
		{"empty_save", T_EMPTY}, {"no_card", T_NO_CARD}, {"card_damaged", T_CARD}, {"card_full", T_CARD_FULL},
		{"too_large", T_LARGE},
	};
	for (size_t i = 0; i < sizeof(errors) / sizeof(*errors); i++)
		if (!strcmp(code, errors[i].code)) return errors[i].id;
	return *code ? T_SERVER : T_UNKNOWN;
}
