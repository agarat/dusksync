/* Settings and connection, for the app (main.c) and the background process (background.c). */
#pragma once
#include <3ds.h>

#include "config.h"
#include "sync.h"

#define FOLDER "sdmc:/3ds/dusksync"
#define BACKGROUND 0x000400010F2D5200ULL /* title of background.c */

extern struct config config;
extern char save[256];
extern bool (*net_cancelled)(void); /* optional: gives up on a transfer */

int net_settings(void); /* what config_read returns */
bool net_start(size_t soc_size);
void net_stop(void);
bool net_send(const void *body, size_t len, const char *base, struct sync_reply *reply, enum text *error);
