/* Dusksync for the New 3DS: syncs the save of Twilight Princess 3D, leaves on the process that uploads each new save
   (background.c) and opens the game. */
#include <stdio.h>
#include <string.h>

#include "net.h"
#include "ui.h"

#define GAME 0x000400000D051000ULL /* Twilight Princess 3D */
#define WAIT 3000                  /* ms: time to read the result, or to leave before the game opens */
#define GLOW 1200                  /* ms: the wolf slows down as it gets here without an answer */

/* The process must not sync at the same time as the app. */
static void stop_background(void)
{
	PMAPP_TerminateTitle(BACKGROUND, 5000000000LL);
}

/* Installs the process that comes inside the app, unless that version is already there. It has to be stopped: the system
   does not replace a program that is running, and that is why installing it with FBI could fail. */
static Result install_background(void)
{
	u64 title = BACKGROUND;
	AM_TitleEntry installed;
	Result result = amInit();
	if (R_FAILED(result)) return result;
	bool there = R_SUCCEEDED(AM_GetTitleInfo(MEDIATYPE_NAND, 1, &title, &installed));
	if (there && installed.version == TITLE_VERSION) {
		amExit();
		return 0;
	}
	static uint8_t block[0x10000];
	Handle cia = 0;
	FILE *file = R_SUCCEEDED(romfsInit()) ? fopen("romfs:/background.cia", "rb") : NULL;
	result = file ? 0 : -1;
	if (file) {
		if (there) result = AM_DeleteTitle(MEDIATYPE_NAND, title);
		AM_DeletePendingTitle(MEDIATYPE_NAND, title); /* what an interrupted installation left, if any */
		if (R_SUCCEEDED(result)) result = AM_StartCiaInstall(MEDIATYPE_NAND, &cia);
	}
	u64 offset = 0;
	for (size_t len; cia && R_SUCCEEDED(result) && (len = fread(block, 1, sizeof(block), file)); offset += len) {
		u32 written = 0;
		result = FSFILE_Write(cia, &written, offset, block, len, FS_WRITE_FLUSH);
		if (R_SUCCEEDED(result) && written != len) result = -1;
	}
	if (cia && R_SUCCEEDED(result) && ferror(file)) result = -1;
	if (cia && R_SUCCEEDED(result)) result = AM_FinishCiaInstall(cia);
	else if (cia) AM_CancelCIAInstall(cia);
	if (file) fclose(file);
	romfsExit();
	amExit();
	return result;
}

static Result start_background(void)
{
	Result result = install_background();
	if (R_FAILED(result)) return result;
	FS_ProgramInfo program = {.programId = BACKGROUND, .mediaType = MEDIATYPE_NAND};
	return PMAPP_LaunchTitle(&program, PMLAUNCHFLAG_LOAD_DEPENDENCIES);
}

static void choose_language(void)
{
	u8 language = CFG_LANGUAGE_EN;
	if (R_SUCCEEDED(cfguInit())) {
		CFGU_GetSystemLanguage(&language);
		cfguExit();
	}
	text_language(language == CFG_LANGUAGE_ES ? "es" : "en");
}

static struct {
	enum sync_result result;
	enum text message;
	volatile bool done;
} last;

/* In its own thread, so that the screen keeps moving. */
static void sync_work(void *unused)
{
	last.result = sync_run(save, FOLDER, sync_is_gci, net_send, &last.message);
	last.done = true;
}

/* The framebuffers go by columns, from the bottom up, in BGR. */
static void show(gfxScreen_t screen, const struct canvas *canvas)
{
	uint8_t *out = gfxGetFramebuffer(screen, GFX_LEFT, NULL, NULL);
	for (int x = 0; x < canvas->width; x++)
		for (int y = canvas->height - 1; y >= 0; y--, out += 3) {
			const uint8_t *in = canvas->rgb + (y * canvas->width + x) * 3;
			out[0] = in[2], out[1] = in[1], out[2] = in[0];
		}
}

static void frame(const struct ui *ui)
{
	static uint8_t top_pixels[400 * 240 * 3], bottom_pixels[320 * 240 * 3];
	struct canvas top = {400, 240, top_pixels}, bottom = {320, 240, bottom_pixels};
	ui_top(&top, ui);
	ui_bottom(&bottom, ui);
	show(GFX_TOP, &top);
	show(GFX_BOTTOM, &bottom);
	gfxFlushBuffers();
	gfxSwapBuffers();
	gspWaitForVBlank();
}

static enum ui_button pressed(const struct ui *ui)
{
	hidScanInput();
	u32 keys = hidKeysDown();
	if (ui->mood == UI_BUSY) return UI_NONE;
	if (keys & KEY_START) return UI_EXIT;
	if (keys & KEY_A) return UI_PLAY;
	if (keys & KEY_X && ui->can_retry) return UI_RETRY;
	if (!(keys & KEY_TOUCH)) return UI_NONE;
	touchPosition touch;
	hidTouchRead(&touch);
	return ui_touch(ui, touch.px, touch.py);
}

static void finish(struct ui *ui, char *detail, int size)
{
	bool good = last.result != SYNC_CONFLICT && last.result != SYNC_ERROR;
	ui->mood = good ? UI_LIT : UI_FAIL;
	ui->title = text(last.message);
	if (good) ui_summary(detail, size, sync_summary);
	else snprintf(detail, size, "%s", text(last.result == SYNC_CONFLICT ? T_CHOOSE : T_SAFE));
}

int main(void)
{
	gfxInitDefault();
	choose_language();
	bool pm = R_SUCCEEDED(pmAppInit());
	if (pm) stop_background();
	int line = net_settings();
	if (*config.language && strcmp(config.language, "auto")) text_language(config.language);
	bool network = !line && net_start(0x100000), play = false;

	char title[160], detail[160];
	struct ui ui = {.can_retry = true, .detail = detail};
	Thread worker = NULL;
	u64 start = 0, opens = 0; /* opens: when the game does, or 0 */
	for (enum ui_button button = UI_RETRY; aptMainLoop(); button = pressed(&ui)) {
		if (button == UI_EXIT) break;
		if (button == UI_PLAY || (opens && osGetTime() >= opens)) {
			play = true;
			break;
		}
		if (button == UI_RETRY) {
			last.result = SYNC_ERROR, last.message = T_NETWORK, last.done = false;
			opens = ui.glow = detail[0] = 0, start = osGetTime();
			ui.mood = UI_BUSY, ui.title = text(T_SYNCING);
			if (line) {
				ui.mood = UI_FAIL, ui.title = title, ui.can_retry = false;
				snprintf(title, sizeof(title), text(line < 0 ? T_CONFIG_MISSING : T_CONFIG_LINE), line);
				strcpy(detail, FOLDER "/config.ini");
			} else if (!network || !(worker = threadCreate(sync_work, NULL, 0x10000, 0x31, -2, false))) {
				finish(&ui, detail, sizeof(detail));
			}
		}
		if (ui.mood == UI_BUSY) {
			int spent = osGetTime() - start;
			if (!last.done) ui.glow = 90 * spent / (spent + GLOW);
			else if ((ui.glow += 3) >= 100 || last.result == SYNC_ERROR || last.result == SYNC_CONFLICT) {
				threadJoin(worker, U64_MAX);
				threadFree(worker);
				worker = NULL;
				finish(&ui, detail, sizeof(detail));
				if (ui.mood == UI_LIT && config.open_game) opens = osGetTime() + WAIT;
			}
		}
		u64 now = osGetTime();
		ui.opening = !opens ? 0 : now >= opens ? 100 : 100 - (int)(opens - now) * 99 / WAIT;
		frame(&ui);
	}
	if (worker) {
		threadJoin(worker, U64_MAX);
		threadFree(worker);
	}
	if (network) net_stop();
	if (play) {
		Result result = line ? 0 : pm ? start_background() : -1;
		if (R_FAILED(result)) {
			snprintf(detail, sizeof(detail), "%s (%08lX)", text(T_OPEN_AGAIN), result);
			ui = (struct ui){.mood = UI_FAIL, .title = text(T_NO_BACKGROUND), .detail = detail};
			enum ui_button button = UI_NONE;
			while (aptMainLoop() && (button = pressed(&ui)) == UI_NONE) frame(&ui);
			play = button == UI_PLAY;
		}
		if (play) aptSetChainloader(GAME, MEDIATYPE_SD);
	}
	if (pm) pmAppExit();
	gfxExit();
	return 0;
}
