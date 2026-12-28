/* Runs the shared console code on a PC.
   console sync config.ini save folder card|save [upload] | console watch | console config file | console url text */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../consoles/common/http.h"
#include "../consoles/common/tls.h"

static struct config config;
static struct url url;
static char path[32];

static bool send_save(const void *body, size_t len, const char *base, struct sync_reply *reply, enum text *error)
{
	return http_post(&url, path, config.key, body, len, base, reply, error);
}

static int watch_test(void)
{
	struct sync_watch watch = {.saved = 7, .due = 100};
	assert(!sync_due(&watch, 7, 99) && sync_due(&watch, 7, 100));
	sync_done(&watch, SYNC_SAME, 100);
	assert(!sync_due(&watch, 7, 100000));
	/* 0: it could not be read, the game is writing */
	assert(!sync_due(&watch, 0, 100001) && !sync_due(&watch, 7, 200000));
	/* Two saves in a row: a single upload, after the last one. */
	assert(!sync_due(&watch, 8, 200010) && !sync_due(&watch, 9, 200015));
	assert(!sync_due(&watch, 9, 200015 + SYNC_SETTLE - 1) && sync_due(&watch, 9, 200015 + SYNC_SETTLE));
	sync_done(&watch, SYNC_ERROR, 300000);
	assert(!sync_due(&watch, 9, 300000 + SYNC_RETRY - 1) && sync_due(&watch, 9, 300000 + SYNC_RETRY));
	return 0;
}

int main(int argc, char **argv)
{
	if (!strcmp(argv[1], "watch")) return watch_test();
	if (!strcmp(argv[1], "url")) {
		bool ok = url_parse(argv[2], &url);
		printf("%d %s %d %08x\n", ok ? 1 + url.tls : 0, url.host, url.port, (unsigned)url.ip);
		return 0;
	}
	int line = config_read(argv[2], &config);
	if (!strcmp(argv[1], "config")) {
		printf("%d|%s|%s|%s|%s|%s|%d\n", line, config.server, config.key, config.save, config.language, config.region, config.open_game);
		return 0;
	}
	if (line || !url_parse(config.server, &url)) return 90;
	for (int id = 0; id < T_COUNT; id++) assert(text(id));
	bool card = !strcmp(argv[5], "card");
	snprintf(path, sizeof(path), "/sync/v1/%s", argv[5]);
	char ca[300];
	snprintf(ca, sizeof(ca), "%s/ca.pem", argv[4]);
	tls_extra_ca = ca;
	enum text message = T_COUNT;
	int result = (argc > 6 ? sync_upload : sync_run)(argv[3], argv[4], card ? sync_is_card : sync_is_gci, send_save, &message);
	puts(text(message));
	return result;
}
