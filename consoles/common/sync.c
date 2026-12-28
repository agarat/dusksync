#include "sync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define BACKUPS 5
#define PATH_LEN 320
#define HEX "0123456789abcdef"

bool sync_is_gci(const uint8_t *data, size_t len)
{
	(void)data;
	return len == 64 + 4 * 8192;
}

bool sync_is_card(const uint8_t *data, size_t len)
{
	return len > 0x24 && len <= 8 * 1024 * 1024 && len == (size_t)(data[0x22] << 8 | data[0x23]) * 0x20000;
}

static uint8_t *read_file(const char *path, size_t *len)
{
	*len = 0;
	FILE *file = fopen(path, "rb");
	if (!file) return NULL;
	uint8_t *data = NULL;
	long size = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
	if (size > 0 && fseek(file, 0, SEEK_SET) == 0 && (data = malloc(size)) && fread(data, 1, size, file) != (size_t)size) {
		free(data);
		data = NULL;
	}
	fclose(file);
	*len = data ? (size_t)size : 0;
	return data;
}

/* Writes and reads back: a failing SD card must not replace a good save. */
static bool write_file(const char *path, const void *data, size_t len)
{
	FILE *file = fopen(path, "wb");
	if (!file) return false;
	bool ok = fwrite(data, 1, len, file) == len;
	ok = fclose(file) == 0 && ok;
	size_t back_len = 0;
	uint8_t *back = ok ? read_file(path, &back_len) : NULL;
	ok = back && back_len == len && memcmp(back, data, len) == 0;
	free(back);
	return ok;
}

static bool exists(const char *path)
{
	FILE *file = fopen(path, "rb");
	if (file) fclose(file);
	return file != NULL;
}

static void header(const char *headers, const char *name, char *value, size_t value_len)
{
	size_t name_len = strlen(name);
	value[0] = 0;
	for (const char *line = headers; (line = strstr(line, "\r\n"));) {
		line += 2;
		if (strncasecmp(line, name, name_len) || line[name_len] != ':') continue;
		line += name_len + 1;
		line += strspn(line, " \t");
		snprintf(value, value_len, "%.*s", (int)strcspn(line, "\r\n"), line);
		return;
	}
}

bool sync_parse(struct sync_reply *reply)
{
	uint8_t *end = NULL;
	for (size_t i = 0; i + 4 <= reply->raw_len && !end; i++)
		if (!memcmp(reply->raw + i, "\r\n\r\n", 4)) end = reply->raw + i;
	if (!end || strncmp((char *)reply->raw, "HTTP/", 5)) return false;
	end[2] = 0;
	const char *headers = (const char *)reply->raw;
	reply->status = strtol(headers + strcspn(headers, " \r"), NULL, 10);
	reply->body = end + 4;
	reply->len = reply->raw_len - (reply->body - reply->raw);
	char length[16];
	header(headers, "Content-Length", length, sizeof(length));
	header(headers, "X-Dusksync-Action", reply->action, sizeof(reply->action));
	header(headers, "X-Dusksync-Version", reply->version, sizeof(reply->version));
	header(headers, "X-Dusksync-Error", reply->error, sizeof(reply->error));
	return !*length || strtoul(length, NULL, 10) == reply->len;
}

static bool replace(const char *save, const char *folder, const uint8_t *old, size_t old_len, const uint8_t *next, size_t len)
{
	char from[PATH_LEN], to[PATH_LEN];
	if (old) {
		/* The backup is complete before the earlier ones move. */
		snprintf(from, sizeof(from), "%s/backup-0", folder);
		if (!write_file(from, old, old_len)) return false;
		for (int n = BACKUPS; n > 0; n--) {
			snprintf(to, sizeof(to), "%s/backup-%d", folder, n);
			snprintf(from, sizeof(from), "%s/backup-%d", folder, n - 1);
			if (!exists(from)) continue;
			remove(to); /* rename does not replace on FAT */
			if (rename(from, to)) return false;
		}
	}
	snprintf(from, sizeof(from), "%s.new", save);
	if (!write_file(from, next, len)) return false;
	remove(save);
	return rename(from, save) == 0;
}

/* A cut between removing the old save and placing the new one leaves only the new one, already complete. */
static bool recover(const char *save, sync_valid valid)
{
	char path[PATH_LEN];
	snprintf(path, sizeof(path), "%s.new", save);
	if (exists(save) || !exists(path)) return true;
	size_t len;
	uint8_t *next = read_file(path, &len);
	bool complete = next && valid(next, len);
	free(next);
	if (complete) return rename(path, save) == 0;
	remove(path);
	return true;
}

static enum sync_result understand(const struct sync_reply *reply, enum text *message)
{
	bool version = strspn(reply->version, HEX) == 64;
	if (reply->status == 409 && !strcmp(reply->action, "conflict")) return *message = T_CONFLICT, SYNC_CONFLICT;
	if (reply->status != 200) return *message = text_error(reply->error), SYNC_ERROR;
	if (!strcmp(reply->action, "same") && !*reply->version) return *message = T_NOTHING, SYNC_SAME;
	if (version && !strcmp(reply->action, "same")) return *message = T_SAME, SYNC_SAME;
	if (version && !strcmp(reply->action, "uploaded")) return *message = T_UPLOADED, SYNC_UPLOADED;
	if (version && !strcmp(reply->action, "download")) return *message = T_DOWNLOADED, SYNC_DOWNLOADED;
	return *message = T_UNKNOWN, SYNC_ERROR;
}

static enum sync_result run(const char *save, const char *folder, sync_valid valid, sync_send send, bool in_use, enum text *message)
{
	if (!in_use && !recover(save, valid)) return *message = T_RECOVER, SYNC_ERROR;
	size_t len;
	uint8_t *local = read_file(save, &len);
	if (local ? !valid(local, len) : exists(save)) {
		free(local);
		return *message = T_READ, SYNC_ERROR;
	}
	char path[PATH_LEN], base[65] = "";
	snprintf(path, sizeof(path), "%s/version.txt", folder);
	FILE *file = fopen(path, "rb");
	if (file) {
		if (!fgets(base, sizeof(base), file)) base[0] = 0;
		fclose(file);
		base[strspn(base, HEX)] = 0;
	}

	struct sync_reply reply = {0};
	enum sync_result result = SYNC_ERROR;
	bool remember = false;
	if (!send(local, len, base, &reply, message)) {
		/* send already said why */
	} else if (!sync_parse(&reply))
		*message = T_CUT;
	else {
		result = understand(&reply, message);
		remember = (result == SYNC_SAME || result == SYNC_UPLOADED) && *reply.version;
		if (result == SYNC_DOWNLOADED && (!valid(reply.body, reply.len) || (local && reply.len != len)))
			*message = T_UNKNOWN, result = SYNC_ERROR;
		else if (result == SYNC_DOWNLOADED && in_use)
			*message = T_NEWER; /* not remembered: it has to be offered again */
		else if (result == SYNC_DOWNLOADED) {
			remember = replace(save, folder, local, len, reply.body, reply.len);
			if (!remember) *message = T_WRITE, result = SYNC_ERROR;
		}
	}
	/* If this fails, next time the server recognizes the save by its contents. */
	if (remember && strcmp(base, reply.version)) write_file(path, reply.version, strlen(reply.version));
	free(reply.raw);
	free(local);
	return result;
}

enum sync_result sync_run(const char *save, const char *folder, sync_valid valid, sync_send send, enum text *message)
{
	return run(save, folder, valid, send, false, message);
}

enum sync_result sync_upload(const char *save, const char *folder, sync_valid valid, sync_send send, enum text *message)
{
	return run(save, folder, valid, send, true, message);
}

bool sync_due(struct sync_watch *watch, uint32_t saved, int64_t now)
{
	if (saved && saved != watch->saved) {
		watch->saved = saved;
		watch->due = now + SYNC_SETTLE;
	}
	return now >= watch->due;
}

void sync_done(struct sync_watch *watch, enum sync_result result, int64_t now)
{
	watch->due = result == SYNC_ERROR ? now + SYNC_RETRY : INT64_MAX;
}
