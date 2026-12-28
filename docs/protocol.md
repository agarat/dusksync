# How it works

Each console sends its save and the version it had after its last sync, its *base*. The server decides by contents:

| The console's save | The server's save | Result |
| --- | --- | --- |
| Same as the server's | | `same` |
| Changed since the base | Same as the base | `uploaded` |
| Same as the base, or missing | Changed since the base | `download` |
| Changed since the base | Changed since the base | `conflict`: both are kept until someone chooses |

Clocks do not take part: those of the consoles are often wrong.

## Request

`POST /sync/v1/save` with a `.gci` file, or `POST /sync/v1/card` with a whole memory card image (`.raw`) compressed with zlib. An empty body means that there is no save.

| Header | Value |
| --- | --- |
| `Authorization` | `Bearer KEY`, the console's key |
| `X-Dusksync-Base` | Version after the last sync, or empty |

## Answer

| Status | Meaning |
| --- | --- |
| 200 | `X-Dusksync-Action` is `same`, `uploaded` or `download`. With `download` the body is the new file, in the format that was sent; a card, compressed too |
| 409 | `X-Dusksync-Action: conflict` |
| 401, 400, 413, 422 | `X-Dusksync-Error` says why: `unauthorized`, `bad_request`, `too_large`, `wrong_region`, `not_a_save`, `empty_save`, `save_damaged`, `no_card`, `card_damaged` or `card_full` |

`X-Dusksync-Summary`, optional and with 200, describes the current save to show it: quarters of a heart, rupees and the name in UTF-8 of the console that saved it, as in `20 300 Living room`.

`X-Dusksync-Version` is the new base: the SHA-256 of the save's data without the 64-byte `.gci` header, or empty if the server has no saves. Store it only after `same`, `uploaded`, or once the downloaded file is in place.

An answer without these headers does not come from Dusksync: leave the save alone. `GET /sync/health` answers `ok`, without a key.

## Formats

The common format is the GameCube's `.gci`: a header of 64 bytes and 4 blocks of 8 KB, 32,832 bytes in total. Dates count seconds since 2000 in local time, with a clock of 40.5 MHz.

- **Wii:** Nintendont's card uses the Wii's clock, 60.75 MHz. The server converts dates and replaces only this game's file in the card.
- **Switch:** Dusklight stores dates in UTC. The console's type, set with `dusksync add`, tells the server to convert them.
- **Dusklight and Twilight Princess 3D** write the checksum of each block with its bytes in reverse order. The original game does not accept it, so the server corrects it.
