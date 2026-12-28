/* Background process: uploads the save shortly after each time the game saves, while it runs.
   The app (main.c) starts it, and it ends when the console turns off or the app opens again. */
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "net.h"

#define HEAP_SIZE 0x200000
#define SOC_BUFFER 0x20000
#define LEAVE 0x100 /* the system asks to end */
#define GAME_SAVED 0x54505356 /* "TPSV": the game tells that a save is complete. Versions that do not are checked every 10 s. */

static Handle notification;
static bool leaving, called, calls; /* called: the game saved since the last look; calls: this version of the game does it */

/* A system process has no screen, buttons or APT: only memory, services and the SD card. */
void __system_allocateHeaps(void)
{
	extern char *fake_heap_start, *fake_heap_end;
	u32 heap = 0;
	if (R_FAILED(svcControlMemory(&heap, 0x08000000, 0, HEAP_SIZE, MEMOP_ALLOC, MEMPERM_READWRITE))) svcExitProcess();
	fake_heap_start = (char *)heap;
	fake_heap_end = fake_heap_start + HEAP_SIZE;
}

void __appInit(void)
{
	if (R_FAILED(srvInit()) || R_FAILED(fsInit()) || R_FAILED(archiveMountSdmc())) svcExitProcess();
}

void __appExit(void)
{
	archiveUnmountAll();
	fsExit();
	srvExit();
}

static bool wait_leave(s64 nanoseconds)
{
	u32 id = 0;
	while (!leaving && svcWaitSynchronization(notification, nanoseconds) == 0) {
		if (R_SUCCEEDED(srvReceiveNotification(&id))) {
			if (id == LEAVE) leaving = true;
			if (id == GAME_SAVED) called = calls = true;
		}
		nanoseconds = 0;
	}
	return leaving;
}

static bool cancelled(void)
{
	return wait_leave(0);
}

static void report(const char *message)
{
	FILE *file = fopen(FOLDER "/background.txt", "w");
	if (!file) return;
	time_t now = time(NULL);
	char date[32];
	strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", gmtime(&now));
	fprintf(file, "%s %s\n", date, message);
	fclose(file);
}

enum light { LIGHT_OFF, LIGHT_WAIT, LIGHT_DONE, LIGHT_FAIL };

/* The notification light: blue pulses from the save until the upload ends, then 5 s of green or three long red flashes. */
static void light(enum light state)
{
	/* 32 steps of 1/4 s, each one fading into the next. The unit is 1/512 s, minus one; older libctru headers say 1/16. 0xFF: once. */
	InfoLedPattern pattern = {.delay = 127, .smoothing = 127, .loopDelay = state == LIGHT_WAIT ? 0 : 0xFF};
	for (int step = 0; step < 32; step++) {
		if (state == LIGHT_WAIT && step % 8 < 4) pattern.bluePattern[step] = 0xFF;
		if (state == LIGHT_DONE && step < 20) pattern.greenPattern[step] = 0xFF;
		if (state == LIGHT_FAIL && step < 30 && step % 10 < 6) pattern.redPattern[step] = 0xFF;
	}
	if (R_FAILED(mcuHwcInit())) return;
	MCUHWC_SetInfoLedPattern(&pattern);
	mcuHwcExit();
}

/* The time that the game writes in the header when it saves; the date of the file does not change. The file stays open
   as little as possible: if the game saved in that instant it would show an error and have to save again. */
static uint32_t last_save(void)
{
	uint32_t time = 0;
	FILE *file = fopen(save, "rb");
	if (!file) return 0;
	setvbuf(file, NULL, _IONBF, 0);
	if (fseek(file, 40, SEEK_SET) || fread(&time, sizeof(time), 1, file) != 1) time = 0;
	fclose(file);
	return time;
}

static int64_t now(void)
{
	return svcGetSystemTick() / SYSCLOCK_ARM11;
}

int main(void)
{
	if (R_FAILED(srvEnableNotification(&notification))) return 0;
	net_cancelled = cancelled;
	bool ready = !net_settings();
	if (!strcmp(config.language, "es")) text_language("es");
	if (ready && !net_start(SOC_BUFFER)) {
		report(text(T_NETWORK));
		ready = false;
	}
	if (!ready) return 0;
	report("OK");

	srvSubscribe(GAME_SAVED);
	uint32_t saved = last_save();
	struct sync_watch watch = {saved, now() + SYNC_RETRY};
	bool failing = false; /* without network it retries every minute: tell only the first time */
	bool waiting = false; /* the light is blue */
	for (;;) {
		bool idle = calls && saved && watch.due == INT64_MAX; /* nothing to do until the game calls */
		if (wait_leave(called ? 0 : idle ? -1 : sync_wait(&watch, now()) * 1000000000LL)) break;
		called = false;
		uint32_t before = watch.saved;
		saved = last_save();
		bool due = sync_due(&watch, saved, now());
		if (watch.saved != before && !waiting) {
			light(LIGHT_WAIT);
			waiting = true;
		}
		if (!due) continue;
		enum text message = T_READ;
		enum sync_result result = sync_upload(save, FOLDER, sync_is_gci, net_send, &message);
		sync_done(&watch, result, now());
		if (leaving) break;
		report(text(message));
		bool failed = result != SYNC_UPLOADED && result != SYNC_SAME;
		if (failed ? waiting || !failing : waiting || result == SYNC_UPLOADED) light(failed ? LIGHT_FAIL : LIGHT_DONE);
		waiting = false;
		failing = failed;
	}
	if (waiting) light(LIGHT_OFF);
	net_stop();
	return 0;
}
