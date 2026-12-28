/* The way back from a game. Programs opened from the Homebrew Channel find its return code in memory, and Nintendont
   runs it when the game exits. That code accepts the title to open; with ours, leaving the game syncs again. */
#pragma once
#include <gccore.h>
#include <stdbool.h>
#include <string.h>

#define CHANNEL 0x0001000144534B53ULL /* DSKS */
#define STUB 0x80001800
#define STUB_SIZE 0x1800
#define STUB_MAGIC (*(volatile u64 *)0x80002F00)
#define STUB_TITLE (*(volatile u64 *)0x80002F08)
#define STUB_ENABLED 0x4C4F41444B544858ULL

static inline bool channel_opened(void)
{
	return !memcmp((void *)(STUB + 4), "STUBHAXX", 8) && STUB_MAGIC == STUB_ENABLED && STUB_TITLE == CHANNEL;
}

/* Without return code, as in a console that opened the app in another way, this changes nothing. */
static inline void channel_return(void)
{
	STUB_MAGIC = STUB_ENABLED;
	STUB_TITLE = CHANNEL;
	DCFlushRange((void *)&STUB_MAGIC, 16);
}

static inline bool channel_installed(void)
{
	u32 tickets = 0;
	return ES_GetNumTicketViews(CHANNEL, &tickets) >= 0 && tickets;
}
