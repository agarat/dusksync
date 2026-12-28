/* Dusksync for the New 3DS: syncs the save of Twilight Princess 3D, leaves on the process that uploads each new save
   (background.c) and opens the game. */
#include <stdio.h>
#include <string.h>

#include "net.h"

#define GAME 0x000400000D051000ULL /* Twilight Princess 3D */
#define WAIT_FRAMES 180            /* time to read the result, or to leave before the game opens */

/* The process must not sync at the same time as the app. */
static void stop_background(void)
{
	PMAPP_TerminateTitle(BACKGROUND, 5000000000LL);
}

static Result start_background(void)
{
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

int main(void)
{
	gfxInitDefault();
	consoleInit(GFX_TOP, NULL);
	printf("Dusksync " VERSION "\n\n");
	choose_language();
	bool pm = R_SUCCEEDED(pmAppInit());
	if (pm) stop_background();
	int line = net_settings();
	if (*config.language && strcmp(config.language, "auto")) text_language(config.language);
	bool network = !line && net_start(0x100000), play = false;
	int countdown = 0;

	for (u32 pressed = KEY_X; aptMainLoop(); pressed = hidKeysDown()) {
		if (pressed & KEY_START) break;
		if (pressed & KEY_A || (countdown && !--countdown)) {
			play = true;
			break;
		}
		if (pressed & KEY_X) {
			enum text message = T_NETWORK;
			enum sync_result result = SYNC_ERROR;
			if (line) {
				printf(text(line < 0 ? T_CONFIG_MISSING : T_CONFIG_LINE), line);
				printf(":\n" FOLDER "/config.ini\n");
			} else {
				printf("%s\n", text(T_SYNCING));
				if (network) result = sync_run(save, FOLDER, sync_is_gci, net_send, &message);
				printf("\n%s.\n", text(message));
			}
			if (result == SYNC_CONFLICT) printf("%s\n", text(T_CHOOSE));
			if (result == SYNC_ERROR) printf("%s\n", text(T_SAFE));
			countdown = result == SYNC_CONFLICT || result == SYNC_ERROR || !config.open_game ? 0 : WAIT_FRAMES;
			if (countdown) printf("\n%s\n", text(T_OPENING));
			printf("\n%s\n", text(T_KEYS_3DS));
		}
		gfxFlushBuffers();
		gfxSwapBuffers();
		gspWaitForVBlank();
		hidScanInput();
	}
	if (network) net_stop();
	if (play) {
		Result result = line ? 0 : pm ? start_background() : -1;
		if (R_FAILED(result)) {
			printf("\n%s (%08lX)\n\n%s\n", text(T_NO_BACKGROUND), result, text(T_KEYS_3DS));
			while (aptMainLoop()) {
				gspWaitForVBlank();
				hidScanInput();
				if (hidKeysDown() & KEY_START) play = false;
				if (hidKeysDown() & (KEY_A | KEY_START)) break;
			}
		}
		if (play) aptSetChainloader(GAME, MEDIATYPE_SD);
	}
	if (pm) pmAppExit();
	gfxExit();
	return 0;
}
