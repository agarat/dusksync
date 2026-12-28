/* The Dusksync channel: leaves the way back from the game to this same channel, and opens the app from the SD card or
   USB drive. This program is under the GPL, version 2, because it carries the Homebrew Channel's return code (stub/). */
#include <fat.h>
#include <gccore.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../wii/source/channel.h"
#include "../wii/source/dolboot.h"
#include "stub_bin.h"

static bool open_app(const char *path)
{
	FILE *file = fopen(path, "rb");
	if (!file) return false;
	fseek(file, 0, SEEK_END);
	long size = ftell(file);
	rewind(file);
	uint8_t *dol = size > 0 ? memalign(32, size) : NULL;
	bool ok = dol && fread(dol, 1, size, file) == (size_t)size;
	fclose(file);
	char problem[96];
	if (ok && !dol_validate(dol, size, problem, sizeof(problem))) {
		fatUnmount("sd:");
		fatUnmount("usb:");
		dol_boot(dol, size, path, NULL, 0);
	}
	free(dol);
	return false;
}

int main(void)
{
	memcpy((void *)STUB, stub_bin, stub_bin_size);
	channel_return();
	DCFlushRange((void *)STUB, STUB_SIZE);
	ICInvalidateRange((void *)STUB, STUB_SIZE);

	VIDEO_Init();
	fatInitDefault();
	open_app("sd:/apps/dusksync/boot.dol");
	open_app("usb:/apps/dusksync/boot.dol");

	GXRModeObj *mode = VIDEO_GetPreferredMode(NULL);
	void *screen = MEM_K0_TO_K1(SYS_AllocateFramebuffer(mode));
	CON_Init(screen, 0, 0, mode->fbWidth, mode->xfbHeight, mode->fbWidth * VI_DISPLAY_PIX_SZ);
	VIDEO_Configure(mode);
	VIDEO_SetNextFramebuffer(screen);
	VIDEO_SetBlack(false);
	VIDEO_Flush();
	printf("\x1b[4;4HDusksync: /apps/dusksync/boot.dol?\n\n    SD / USB");
	sleep(8);
	SYS_ResetSystem(SYS_RETURNTOMENU, 0, 0);
	return 0;
}
