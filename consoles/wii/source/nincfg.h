/* Nintendont's own settings, nincfg.bin. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Makes the copy in memory start the game directly. False if it is not usable or its game is another one. */
bool nincfg_autoboot(uint8_t *data, size_t len, const char *game);

/* Whether all games share one card, ninmem.raw. */
bool nincfg_shared_card(const uint8_t *data, size_t len);
