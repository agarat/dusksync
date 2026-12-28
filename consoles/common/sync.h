/* Sync core of the Wii and the 3DS. The server decides; this only sends, backs up and replaces. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "text.h"

#ifdef __cplusplus
extern "C" {
#endif

enum sync_result { SYNC_SAME, SYNC_UPLOADED, SYNC_DOWNLOADED, SYNC_CONFLICT, SYNC_ERROR };

struct sync_reply {
	int status;
	char action[16], version[65], error[32], summary[96];
	const uint8_t *body;
	size_t len;
	uint8_t *raw; /* the whole answer, headers included; whoever receives it frees it */
	size_t raw_len;
};

/* Splits raw into the other fields. False if the answer is incomplete. */
bool sync_parse(struct sync_reply *reply);

/* Sends the save (body may be NULL) and leaves the whole HTTP answer in reply->raw, parsed or not. On failure sets *error. */
typedef bool (*sync_send)(const void *body, size_t len, const char *base, struct sync_reply *reply, enum text *error);

/* Whether a file has the size of a save. */
typedef bool (*sync_valid)(const uint8_t *data, size_t len);
bool sync_is_gci(const uint8_t *data, size_t len);
bool sync_is_card(const uint8_t *data, size_t len);

/* folder: where version.txt and the backups go. *message always gets something to show. */
enum sync_result sync_run(const char *save, const char *folder, sync_valid valid, sync_send send, enum text *message);

/* What the server says of the current save after the last sync: quarters of a heart, rupees and console. May be empty. */
extern char sync_summary[96];

/* The same with the game open: it only uploads and never touches the save. */
enum sync_result sync_upload(const char *save, const char *folder, sync_valid valid, sync_send send, enum text *message);

/* When to upload, in seconds. saved: time of the last save, or 0 if it could not be read. */
#define SYNC_SETTLE 6 /* after the last change */
#define SYNC_RETRY 60 /* without network */
struct sync_watch {
	uint32_t saved;
	int64_t due;
};
bool sync_due(struct sync_watch *watch, uint32_t saved, int64_t now);
int sync_wait(const struct sync_watch *watch, int64_t now); /* how long to sleep before looking again */
void sync_done(struct sync_watch *watch, enum sync_result result, int64_t now);

#ifdef __cplusplus
}
#endif
