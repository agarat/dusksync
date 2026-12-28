/* config.ini and the server address. Shared by the three consoles. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct config {
	char server[128], key[128];
	char save[256];   /* empty: the usual path */
	char language[8]; /* auto, en or es */
	char region[4];   /* USA or EUR */
	bool open_game; /* 3DS: without waiting for a button */
	bool music;     /* Wii */
};

/* Returns 0, the number of the line that is wrong, or -1 if the file cannot be read or lacks server or key. */
int config_read(const char *path, struct config *config);

struct url {
	bool tls;
	char host[100];
	int port;
	uint32_t ip; /* 0 if host is a name */
};

/* Accepts https://name[:port], and http:// only for private IPv4 addresses: elsewhere the key would travel in the open. */
bool url_parse(const char *text, struct url *url);

#ifdef __cplusplus
}
#endif
