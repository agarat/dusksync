#include "sync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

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
	header(headers, "X-Dusksync-Summary", reply->summary, sizeof(reply->summary));
	return !*length || strtoul(length, NULL, 10) == reply->len;
}
