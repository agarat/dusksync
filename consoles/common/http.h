/* A small HTTP client for the Wii, and for the Switch inside a home network. The 3DS uses libcurl. */
#pragma once
#include "config.h"
#include "sync.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Polled while waiting; true gives up. */
extern bool (*http_cancelled)(void);

bool http_post(const struct url *url, const char *path, const char *key, const void *body, size_t len, const char *base,
               struct sync_reply *reply, enum text *error);

/* The same for a memory card, compressed both ways. Leaves the reply already parsed. */
bool http_post_card(const struct url *url, const char *path, const char *key, const void *body, size_t len, const char *base,
                    struct sync_reply *reply, enum text *error);

#ifdef __cplusplus
}
#endif
