/* Dusksync for the Wii: syncs the Twilight Princess save and opens the game in Nintendont. */
#include <fat.h>
#include <gccore.h>
#include <malloc.h>
#include <network.h>
#include <ogc/conf.h>
#include <ogc/lwp.h>
#include <ogc/lwp_watchdog.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wiiuse/wpad.h>

#include "channel.h"
#include "dolboot.h"
#include "http.h"
#include "nincfg.h"
#include "tls.h"
#include "ui.h"

#define NETWORK_MS 45000

static struct config config;
static struct url url;
static char device[8] = "sd:", folder[128] = "sd:/apps/dusksync", save[256];
static const char *game = "GZ2E";
static GXRModeObj *mode;

/* What the thread that syncs leaves for the screen. */
static struct {
	enum sync_result result;
	enum text message;
	volatile enum text doing;
	volatile bool done;
} last;
static volatile bool skipped;

static enum ui_button pressed(const struct ui *ui)
{
	WPAD_ScanPads();
	PAD_ScanPads();
	u32 wii = WPAD_ButtonsDown(0);
	u16 gc = PAD_ButtonsDown(0);
	if ((wii & WPAD_BUTTON_B) || (gc & PAD_BUTTON_B)) skipped = true;
	if (ui->mood == UI_BUSY) return UI_NONE;
	if ((wii & WPAD_BUTTON_HOME) || (gc & PAD_BUTTON_START)) return UI_EXIT;
	if ((wii & WPAD_BUTTON_A) || (gc & PAD_BUTTON_A)) return UI_PLAY;
	return ui->can_retry && ((wii & WPAD_BUTTON_1) || (gc & PAD_BUTTON_X)) ? UI_RETRY : UI_NONE;
}

static bool cancelled(void)
{
	return skipped;
}

/* The video memory holds pairs of pixels: two of brightness and one color for both. */
static void frame(const struct ui *ui)
{
	static uint8_t pixels[640 * 480 * 3];
	static struct canvas canvas = {640, 480, pixels};
	static u8 *screens[2];
	static int current;
	current ^= 1;
	if (!screens[current]) {
		screens[current] = MEM_K0_TO_K1(SYS_AllocateFramebuffer(mode));
		VIDEO_ClearFrameBuffer(mode, screens[current], COLOR_BLACK);
	}
	ui_clear(&canvas);
	ui_status(&canvas, ui);
	ui_buttons(&canvas, ui);
	int skip = (mode->xfbHeight - canvas.height) / 2; /* 50 Hz has more lines */
	u32 *out = (u32 *)(screens[current] + (skip > 0 ? skip : 0) * mode->fbWidth * VI_DISPLAY_PIX_SZ);
	for (const uint8_t *in = pixels, *end = pixels + sizeof(pixels); in < end; in += 6) {
		int r = in[0] + in[3], g = in[1] + in[4], b = in[2] + in[5];
		u32 left = ((66 * in[0] + 129 * in[1] + 25 * in[2]) >> 8) + 16, right = ((66 * in[3] + 129 * in[4] + 25 * in[5]) >> 8) + 16;
		u32 blue = ((-38 * r - 74 * g + 112 * b) >> 9) + 128, red = ((112 * r - 94 * g - 18 * b) >> 9) + 128;
		*out++ = left << 24 | blue << 16 | right << 8 | red;
	}
	VIDEO_SetNextFramebuffer(screens[current]);
	VIDEO_Flush();
	VIDEO_WaitVSync();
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
	last.doing = T_CONNECTING;
	if (!network_up()) return *error = T_OFFLINE, false;
	last.doing = T_SYNCING;
	return http_post_card(&url, "/sync/v1/card", config.key, body, len, base, reply, error);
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

/* Only returns if it could not. */
static void play(struct ui *ui, char *detail, int size)
{
	char problem[96] = "", loader[64];
	size_t dol_len, settings_len;
	snprintf(loader, sizeof(loader), "%s/apps/Nintendont/boot.dol", device);
	u8 *dol = load(loader, &dol_len), *settings = load_from_device("/nincfg.bin", &settings_len);
	if (!dol || dol_validate(dol, dol_len, problem, sizeof(problem))) {
		snprintf(detail, size, "%s", *problem ? problem : loader);
		ui->mood = UI_FAIL, ui->title = text(T_NO_LOADER);
		free(dol);
		free(settings);
		return;
	}
	bool direct = nincfg_autoboot(settings, settings_len, game);
	ui->mood = UI_LIT, ui->title = text(direct ? T_OPENING : T_MENU), ui->opening = 100, detail[0] = 0;
	frame(ui);
	if (!direct) sleep(3);
	if (channel_installed()) channel_return(); /* leaving the game opens Dusksync, which uploads the save */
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

/* On failure leaves the reason in title and detail. */
static bool prepare(char *title, char *detail, int size)
{
	static char authorities[160];
	text_language(CONF_GetLanguage() == CONF_LANG_SPANISH ? "es" : "en");
	int line = -1;
	if (fatInitDefault()) {
		snprintf(detail, size, "%s/config.ini", folder);
		line = config_read(detail, &config);
	}
	if (strcmp(config.language, "auto") && *config.language) text_language(config.language);
	if (line) {
		snprintf(title, size, text(line < 0 ? T_CONFIG_MISSING : T_CONFIG_LINE), line);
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

/* In its own thread, so that the screen keeps moving. */
static void *sync_work(void *unused)
{
	last.result = sync_run(save, folder, sync_is_card, send_card, &last.message);
	last.done = true;
	return NULL;
}

static void finish(struct ui *ui, char *detail, int size)
{
	bool good = last.result != SYNC_CONFLICT && last.result != SYNC_ERROR;
	ui->mood = good ? UI_LIT : UI_FAIL;
	ui->title = text(last.message);
	if (good) ui_summary(detail, size, sync_summary);
	else snprintf(detail, size, "%s", text(last.result == SYNC_CONFLICT ? T_CHOOSE : T_SAFE));
}

int main(int argc, char **argv)
{
	VIDEO_Init();
	mode = VIDEO_GetPreferredMode(NULL);
	VIDEO_Configure(mode);
	WPAD_Init();
	PAD_Init();
	http_cancelled = cancelled;

	static char title[160], detail[160];
	locate(argc ? argv[0] : NULL);
	bool ready = prepare(title, detail, sizeof(detail));
	bool from_channel = channel_opened();
	struct ui ui = {.mood = UI_FAIL, .title = title, .detail = detail, .can_retry = ready};
	lwp_t worker = LWP_THREAD_NULL;
	u64 start = 0;
	for (enum ui_button button = ready ? UI_RETRY : UI_NONE;; button = pressed(&ui)) {
		if (button == UI_EXIT) {
			if (from_channel) SYS_ResetSystem(SYS_RETURNTOMENU, 0, 0); /* the way back would open the channel again */
			return 0;
		}
		if (button == UI_PLAY) play(&ui, detail, sizeof(detail));
		if (button == UI_RETRY) {
			skipped = last.done = false;
			last.result = SYNC_ERROR, last.message = T_READ, last.doing = T_SYNCING;
			ui.mood = UI_BUSY, ui.glow = ui.opening = detail[0] = 0, start = gettime();
			if (LWP_CreateThread(&worker, sync_work, NULL, NULL, 0x20000, 50) < 0) finish(&ui, detail, sizeof(detail));
		}
		if (ui.mood == UI_BUSY) {
			ui.title = text(last.doing);
			if (!last.done) ui.glow = ui_glow(ticks_to_millisecs(gettime() - start));
			else if ((ui.glow += 3) >= 100 || last.result == SYNC_ERROR || last.result == SYNC_CONFLICT) {
				LWP_JoinThread(worker, NULL);
				finish(&ui, detail, sizeof(detail));
			}
		}
		frame(&ui);
		VIDEO_SetBlack(false);
	}
}
