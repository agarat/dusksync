/* Dusksync for the Wii: syncs the Twilight Princess save and opens the game in Nintendont. */
#include <asndlib.h>
#include <fat.h>
#include <gccore.h>
#include <malloc.h>
#include <network.h>
#include <ogc/conf.h>
#include <ogc/lwp_watchdog.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wiiuse/wpad.h>

#include "dolboot.h"
#include "http.h"
#include "music_pcm.h"
#include "nincfg.h"
#include "tls.h"

#define NETWORK_MS 45000

enum { PLAY = 1, EXIT = 2, RETRY = 4 };

static struct config config;
static struct url url;
static char device[8] = "sd:", folder[128] = "sd:/apps/dusksync", save[256];
static const char *game = "GZ2E";

static int buttons(void)
{
	WPAD_ScanPads();
	PAD_ScanPads();
	u32 wii = WPAD_ButtonsDown(0);
	u16 gc = PAD_ButtonsDown(0);
	return ((wii & WPAD_BUTTON_A) || (gc & PAD_BUTTON_A) ? PLAY : 0) |
	       ((wii & WPAD_BUTTON_HOME) || (gc & PAD_BUTTON_START) ? EXIT : 0) |
	       ((wii & WPAD_BUTTON_1) || (gc & PAD_BUTTON_X) ? RETRY : 0);
}

static bool skipped;

static bool cancelled(void)
{
	WPAD_ScanPads();
	PAD_ScanPads();
	if ((WPAD_ButtonsHeld(0) & WPAD_BUTTON_B) || (PAD_ButtonsHeld(0) & PAD_BUTTON_B)) skipped = true;
	return skipped;
}

static volatile bool net_done;
static volatile s32 net_result;

static s32 net_ready(s32 result, void *unused)
{
	net_result = result;
	net_done = true;
	return 0;
}

/* The Wii's Wi-Fi sometimes fails the first time. */
static bool network_up(void)
{
	static bool up;
	uint64_t deadline = ticks_to_millisecs(gettime()) + NETWORK_MS;
	while (!up) {
		net_done = false;
		s32 started = net_init_async(net_ready, NULL);
		while (started >= 0 && !net_done) {
			if (cancelled() || ticks_to_millisecs(gettime()) > deadline) {
				net_deinit();
				return false;
			}
			usleep(20000);
		}
		up = started >= 0 && net_result >= 0;
		if (up) break;
		net_deinit();
		for (int i = 0; i < 50; i++) {
			if (cancelled() || ticks_to_millisecs(gettime()) > deadline) return false;
			usleep(20000);
		}
	}
	return true;
}

static bool send_card(const void *body, size_t len, const char *base, struct sync_reply *reply, enum text *error)
{
	printf("%s\n", text(T_CONNECTING));
	if (!network_up()) return *error = T_OFFLINE, false;
	printf("%s\n", text(T_SYNCING));
	return http_post(&url, "/sync/v1/card", config.key, body, len, base, reply, error);
}

static u8 *load(const char *path, size_t *len)
{
	*len = 0;
	FILE *file = fopen(path, "rb");
	if (!file) return NULL;
	fseek(file, 0, SEEK_END);
	long size = ftell(file);
	rewind(file);
	u8 *data = size > 0 ? memalign(32, size) : NULL;
	if (data && fread(data, 1, size, file) != (size_t)size) {
		free(data);
		data = NULL;
	}
	fclose(file);
	if (data) *len = size;
	return data;
}

static u8 *load_from_device(const char *path, size_t *len)
{
	char full[64];
	snprintf(full, sizeof(full), "%s%s", device, path);
	return load(full, len);
}

static void music(bool on)
{
	static bool playing;
	if (on == playing) return;
	playing = on;
	if (on) {
		ASND_Init();
		ASND_SetInfiniteVoice(0, VOICE_MONO_16BIT_LE, 32000, 0, (void *)music_pcm, music_pcm_size, 110, 110);
		ASND_Pause(0);
	} else {
		ASND_StopVoice(0);
		ASND_End();
	}
}

static void play(void)
{
	char problem[96] = "", loader[64];
	size_t dol_len, settings_len;
	snprintf(loader, sizeof(loader), "%s/apps/Nintendont/boot.dol", device);
	u8 *dol = load(loader, &dol_len), *settings = load_from_device("/nincfg.bin", &settings_len);
	if (!dol || dol_validate(dol, dol_len, problem, sizeof(problem))) {
		printf("\n%s: %s\n", text(T_NO_LOADER), *problem ? problem : loader);
		free(dol);
		free(settings);
		return;
	}
	bool direct = nincfg_autoboot(settings, settings_len, game);
	printf("\n%s\n", text(direct ? T_OPENING : T_MENU));
	if (!direct) sleep(3);
	music(false);
	net_deinit();
	WPAD_Shutdown();
	fatUnmount(device);
	dol_boot(dol, dol_len, loader, direct ? settings : NULL, direct ? settings_len : 0);
}

/* The app can live on the SD card or on a USB drive: everything else is looked for on the same one. */
static void locate(const char *program)
{
	const char *slash = program ? strrchr(program, '/') : NULL;
	size_t name = program ? strcspn(program, ":") : 0;
	if (!slash || (size_t)(slash - program) >= sizeof(folder) || name + 2 > sizeof(device) || program[name] != ':') return;
	if (strncmp(program, "sd", 2) && strncmp(program, "usb", 3)) return;
	snprintf(folder, sizeof(folder), "%.*s", (int)(slash - program), program);
	snprintf(device, sizeof(device), "%.*s", (int)name + 1, program);
}

static bool prepare(void)
{
	char path[160];
	static char authorities[160];
	text_language(CONF_GetLanguage() == CONF_LANG_SPANISH ? "es" : "en");
	int line = -1;
	if (fatInitDefault()) {
		snprintf(path, sizeof(path), "%s/config.ini", folder);
		line = config_read(path, &config);
	}
	if (strcmp(config.language, "auto") && *config.language) text_language(config.language);
	if (line) {
		if (line < 0) printf("%s:\n%s/config.ini\n", text(T_CONFIG_MISSING), folder);
		else printf(text(T_CONFIG_LINE), line), printf(".\n");
		return false;
	}
	url_parse(config.server, &url);
	snprintf(authorities, sizeof(authorities), "%s/ca.pem", folder);
	tls_extra_ca = authorities;
	if (!strcmp(config.region, "EUR")) game = "GZ2P";
	size_t len;
	u8 *settings = load_from_device("/nincfg.bin", &len);
	if (*config.save) strcpy(save, config.save);
	else snprintf(save, sizeof(save), "%s/saves/%s.raw", device, nincfg_shared_card(settings, len) ? "ninmem" : game);
	free(settings);
	return true;
}

int main(int argc, char **argv)
{
	VIDEO_Init();
	GXRModeObj *mode = VIDEO_GetPreferredMode(NULL);
	void *screen = MEM_K0_TO_K1(SYS_AllocateFramebuffer(mode));
	console_init(screen, 20, 20, mode->fbWidth, mode->xfbHeight, mode->fbWidth * VI_DISPLAY_PIX_SZ);
	VIDEO_Configure(mode);
	VIDEO_SetNextFramebuffer(screen);
	VIDEO_SetBlack(false);
	VIDEO_Flush();
	VIDEO_WaitVSync();
	WPAD_Init();
	PAD_Init();
	http_cancelled = cancelled;
	printf("\x1b[2;0HDusksync " VERSION "\n\n");

	locate(argc ? argv[0] : NULL);
	bool ready = prepare();
	music(config.music || !ready);
	for (int pressed = RETRY;; pressed = buttons()) {
		if (pressed & EXIT) {
			music(false);
			return 0;
		}
		if (pressed & PLAY) play();
		if (pressed & RETRY) {
			skipped = false;
			if (ready) {
				enum text message = T_READ;
				enum sync_result result = sync_run(save, folder, sync_is_card, send_card, &message);
				printf("\n%s.\n", text(message));
				if (result == SYNC_CONFLICT) printf("%s\n", text(T_CHOOSE));
				if (result == SYNC_ERROR) printf("%s\n", text(T_SAFE));
			}
			printf("\n%s\n", text(T_KEYS_WII));
		}
		VIDEO_WaitVSync();
	}
}
