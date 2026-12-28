/* Runs the background process of the 3DS against a simulated console, where time jumps to the next event. */
#include <assert.h>
#include <3ds.h>
#include "../consoles/common/sync.h"

static enum sync_result fake_upload(const char *, const char *, sync_valid, sync_send, enum text *);
#define sync_upload fake_upload
#define main background
#include "../consoles/3ds/source/background.c"
#undef main

struct event { s64 at; u32 id; uint32_t saved; }; /* id 0: the file changes and the game says nothing */
static const struct event *events;
static s64 clock_now;
static int waits;
static u32 pending;
char *fake_heap_start, *fake_heap_end;
static char log_[400];
static enum sync_result answers[8];
static int uploads;
static s64 upload_time;

struct config config = {.language = "en"};
char save[256] = "background-test.gci";
bool (*net_cancelled)(void);
int net_settings(void) { return 0; }
bool net_start(size_t size) { return size > 0; }
void net_stop(void) {}
bool net_send(const void *a, size_t b, const char *c, struct sync_reply *d, enum text *e) { return (void)a, (void)b, (void)c, (void)d, (void)e, false; }

static void note(const char *what)
{
	size_t used = strlen(log_);
	snprintf(log_ + used, sizeof(log_) - used, "%s%lld %s", used ? ", " : "", (long long)clock_now, what);
}

static void write_save(uint32_t saved)
{
	uint8_t data[64] = {0};
	memcpy(data + 40, &saved, 4);
	FILE *file = fopen(save, "wb");
	assert(file && fwrite(data, 1, 64, file) == 64 && !fclose(file));
}

/* Until the end of the wait or the first notification. */
Result svcWaitSynchronization(Handle handle, s64 nanoseconds)
{
	(void)handle;
	if (nanoseconds) waits++;
	assert(waits < 500);
	s64 end = nanoseconds < 0 ? INT64_MAX : clock_now + nanoseconds / 1000000000;
	while (events->at <= end) {
		const struct event *event = events++;
		if (event->at > clock_now) clock_now = event->at;
		if (event->saved) write_save(event->saved);
		if (event->id) return pending = event->id, 0;
	}
	return clock_now = end, -1;
}
Result srvReceiveNotification(u32 *id) { return *id = pending, 0; }
Result srvSubscribe(u32 id) { return assert(id == GAME_SAVED), 0; }
s64 svcGetSystemTick(void) { return clock_now; }

Result MCUHWC_SetInfoLedPattern(const InfoLedPattern *pattern)
{
	assert(pattern->loopDelay == (pattern->bluePattern[0] ? 0 : 0xFF) && !pattern->redPattern[31] && !pattern->greenPattern[31]);
	int green = 0, red = 0;
	for (int step = 0; step < 32; step++) green += pattern->greenPattern[step] > 0, red += pattern->redPattern[step] > 0;
	int step_ms = (pattern->delay + 1) * 1000 / 512;
	assert(step_ms == 250 && (!green || green * step_ms == 5000) && (!red || red * step_ms == 3 * 1500));
	note(pattern->bluePattern[0] ? "blue" : pattern->greenPattern[0] ? "green" : pattern->redPattern[0] ? "red" : "off");
	return 0;
}

static enum sync_result fake_upload(const char *a, const char *b, sync_valid c, sync_send d, enum text *message)
{
	(void)a, (void)b, (void)c, (void)d;
	*message = T_SAME;
	note("upload");
	clock_now += upload_time;
	cancelled();
	return answers[uploads++];
}

static void check(const char *expected, int most_waits, s64 slow, const enum sync_result *results, const struct event *list)
{
	events = list, clock_now = waits = uploads = 0, upload_time = slow, log_[0] = 0;
	leaving = called = calls = false;
	memcpy(answers, results, sizeof(answers));
	write_save(1);
	background();
	if (strcmp(log_, expected) || waits > most_waits) printf("expected %s\n     got %s (%d waits)\n", expected, log_, waits);
}

int main(void)
{
#define ANSWERS (const enum sync_result[8])
#define EVENTS (const struct event[])
	const enum sync_result S = SYNC_SAME, U = SYNC_UPLOADED, E = SYNC_ERROR;
	/* A game that says nothing: found within 10 s. A first look that changes nothing lights nothing. */
	check("60 upload, 110 blue, 116 upload, 116 green", 100, 0, ANSWERS{S, U}, EVENTS{{105, 0, 2}, {300, LEAVE, 0}});
	/* A game that calls: at once, and afterwards it sleeps instead of looking every 10 s. */
	check("60 upload, 105 blue, 111 upload, 111 green, 5000 blue, 5006 upload, 5006 green", 25, 0, ANSWERS{S, U, U},
	      EVENTS{{105, GAME_SAVED, 2}, {5000, GAME_SAVED, 3}, {90000, LEAVE, 0}});
	/* Saving again during the upload is not lost. */
	check("60 upload, 102 blue, 114 upload, 117 green, 117 blue, 123 upload, 126 green", 25, 3, ANSWERS{S, U, U},
	      EVENTS{{102, GAME_SAVED, 2}, {108, GAME_SAVED, 3}, {115, GAME_SAVED, 4}, {9000, LEAVE, 0}});
	/* Without network: red once, silent retries, and green when it goes up. */
	check("60 upload, 100 blue, 106 upload, 106 red, 166 upload, 226 upload, 226 green", 60, 0, ANSWERS{S, E, E, U},
	      EVENTS{{100, GAME_SAVED, 2}, {2000, LEAVE, 0}});
	/* Saving the same thing also ends the blue, and so does leaving. */
	check("60 upload, 100 blue, 106 upload, 106 green, 200 blue, 203 off", 30, 0, ANSWERS{S, S},
	      EVENTS{{100, GAME_SAVED, 2}, {200, GAME_SAVED, 3}, {203, LEAVE, 0}});
	remove(save);
	return 0;
}
