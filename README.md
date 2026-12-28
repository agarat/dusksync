<p align="center"><img src="art/logo.svg" width="400" alt="Dusksync"></p>

**One *Twilight Princess* save across your Wii, New 3DS and Switch.** Save on one console and continue on another. Your own server keeps the save and its history.

**[Download](https://github.com/agarat/dusksync/releases)** · [Install guide](docs/install.md) · [Leer en español](README.es.md)

| Console | Game | How it syncs |
| --- | --- | --- |
| Wii | The GameCube disc in [Nintendont](https://github.com/FIX94/Nintendont) | Open Dusksync before and after playing, or install its channel to return on its own. It syncs and opens the game |
| New 3DS, New 2DS XL | Twilight Princess 3D | Open Dusksync to play. Each time you save, it uploads by itself and the notification light turns green |
| Switch | Dusklight, Alek's Ultimate NX Edition | By itself, when the game opens and each time you save |

All consoles must use the same region, USA or EUR.

<p align="center"><img src="docs/images/wii.png" width="760" alt="The Wii app while it syncs, and with a new save from the Switch"></p>
<p align="center"><img src="docs/images/3ds.png" width="560" alt="The 3DS app, with its two screens"></p>
<p align="center"><img src="docs/images/server.png" width="640" alt="The server's page: the current save, the consoles and the history"></p>

## Your progress is safe

- The server compares contents, not clocks. An old save never replaces a newer one by accident.
- If you play on two consoles without syncing, nothing is overwritten: you choose on the server's page.
- Each console keeps the last five saves that were replaced. The server keeps the last 500 versions and a daily backup.
- Without a connection you can still play, and it syncs later.

## Get started

1. [Set up the server](docs/install.md#1-the-server) on a Raspberry Pi, a NAS or any computer that stays on. It needs Python 3.11 or Docker, and nothing else.
2. [Copy one app to each console](docs/install.md#2-the-consoles).
3. Open it on the console that has your save. That first save goes to the others.

It works inside your home network, or from anywhere [over HTTPS](docs/install.md#away-from-home).

> [!IMPORTANT]
> This is a beta. Copy your save to a computer before the first sync.

## More

- [Install guide](docs/install.md)
- [How it works, and the protocol for other apps](docs/protocol.md)
- [Changes](CHANGELOG.md)

This repository has no games, saves or Nintendo files. It is a fan project, not affiliated with or endorsed by Nintendo. MIT license, except the Wii channel (`consoles/wii-channel`, GPL 2); [other people's work it uses](NOTICE.md).
