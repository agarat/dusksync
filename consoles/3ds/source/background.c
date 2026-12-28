/* Background process: uploads the save shortly after each time the game saves, while it runs.
   The app (main.c) starts it, and it ends when the console turns off or the app opens again. */
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "net.h"

#define HEAP_SIZE 0x200000
#define SOC_BUFFER 0x20000

static Handle notification;
static bool leaving;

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

/* The system asks to end with notification 0x100. */
static bool wait_leave(s64 nanoseconds)
{
	u32 id = 0;
	while (!leaving && svcWaitSynchronization(notification, nanoseconds) == 0) {
		if (R_SUCCEEDED(srvReceiveNotification(&id)) && id == 0x100) leaving = true;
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

/* Three flashes of the notification light: green if it uploaded, red if it did not. */
static void blink(bool ok)
{
	InfoLedPattern pattern = {.delay = 4, .smoothing = 1, .loopDelay = 0xFF}; /* steps of 1/4 s, only once */
	for (int flash = 0; flash < 3; flash++)
		memset((ok ? pattern.greenPattern : pattern.redPattern) + flash * 6, 0xFF, 3);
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

	struct sync_watch watch = {last_save(), now() + SYNC_RETRY};
	bool failing = false; /* without network it retries every minute: tell only the first time */
	while (!wait_leave(sync_wait(&watch, now()) * 1000000000LL)) {
		if (!sync_due(&watch, last_save(), now())) continue;
		enum text message = T_READ;
		enum sync_result result = sync_upload(save, FOLDER, sync_is_gci, net_send, &message);
		sync_done(&watch, result, now());
		if (leaving) break;
		report(text(message));
		bool failed = result != SYNC_UPLOADED && result != SYNC_SAME;
		if (result == SYNC_UPLOADED || (failed && !failing)) blink(!failed);
		failing = failed;
	}
	net_stop();
	return 0;
}
