#include "nincfg.h"

#include <string.h>

/* struct NIN_CFG in Nintendont's common/include/CommonConfig.h */
#define CONFIG 8
#define GAME_PATH 20
#define GAME_ID 536
#define LEAST 544
#define AUTO_BOOT (1u << 7)
#define SHARED_CARD (1u << 13)

static uint32_t word(const uint8_t *data)
{
	return (uint32_t)data[0] << 24 | data[1] << 16 | data[2] << 8 | data[3];
}

static bool usable(const uint8_t *data, size_t len)
{
	return data && len >= LEAST && len <= 2048 && word(data) == 0x01070CF6;
}

bool nincfg_autoboot(uint8_t *data, size_t len, const char *game)
{
	if (!usable(data, len) || !data[GAME_PATH] || memcmp(data + GAME_ID, game, 4)) return false;
	data[CONFIG + 3] |= AUTO_BOOT;
	return true;
}

bool nincfg_shared_card(const uint8_t *data, size_t len)
{
	return usable(data, len) && word(data + CONFIG) & SHARED_CARD;
}
