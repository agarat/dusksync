/* A memory card travels compressed: 2 MB take minutes over the Wii's Wi-Fi, and nearly all of it is empty. */
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "http.h"

#define MAX_CARD (8u * 1024 * 1024)

/* Leaves the reply parsed, with the card unpacked. */
static bool unpack(struct sync_reply *reply)
{
	if (!sync_parse(reply)) return false;
	if (reply->status != 200 || !reply->len) return true;
	uint8_t *card = malloc(MAX_CARD);
	uLongf len = MAX_CARD;
	if (!card || uncompress(card, &len, reply->body, reply->len) != Z_OK) {
		free(card);
		return false;
	}
	free(reply->raw);
	reply->body = reply->raw = card;
	reply->len = reply->raw_len = len;
	return true;
}

bool http_post_card(const struct url *url, const char *path, const char *key, const void *body, size_t len, const char *base,
                    struct sync_reply *reply, enum text *error)
{
	uLongf packed_len = compressBound(len);
	uint8_t *packed = len ? malloc(packed_len) : NULL;
	if (len && (!packed || compress(packed, &packed_len, body, len) != Z_OK)) {
		free(packed);
		return *error = T_READ, false;
	}
	bool ok = http_post(url, path, key, packed, len ? packed_len : 0, base, reply, error);
	free(packed);
	if (ok && !unpack(reply)) return *error = T_CUT, false;
	return ok;
}
