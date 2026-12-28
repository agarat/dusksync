# Install guide

[En español](install.es.md)

## 1. The server

Copy this repository to the computer that stays on:

```sh
git clone https://github.com/agarat/dusksync && cd dusksync
```

Set the time zone your consoles use. The Switch stores its save in UTC and the others in local time, and the server converts it.

**With Docker**

```sh
mkdir data                      # must belong to user 1000
docker compose run --rm dusksync init --timezone America/Santiago
docker compose up -d
```

**Without Docker**, on Linux with Python 3.11 or later:

```sh
export PYTHONPATH=server
python3 -m dusksync init --timezone America/Santiago
python3 -m dusksync serve
```

To start it with the computer, copy `server/dusksync@.service` to `/etc/systemd/system/` and run `sudo systemctl enable --now dusksync@$USER`. It expects the repository in `~/dusksync`.

`init` accepts `--region EUR` and `--language es`. It prints the key of the web page once: write it down. The page is at `http://SERVER:8090`, user `admin`.

Everything else is in `config.toml`, with a comment on each setting.

### Add a console

Run this once per console. Use the address of your server:

```sh
python3 -m dusksync add "living room" --type wii --server http://192.168.1.50:8090 --out sd/wii
```

`--type` is `wii`, `3ds` or `switch`. With Docker, start with `docker compose run --rm dusksync add` and use `--out sd/wii`; the files appear in `data/sd/wii`.

It creates `config.ini`, with the console's key, already in its folder. Copy the contents of `sd/wii` to the root of the SD card. If you lose a console, `python3 -m dusksync remove "living room"` cancels its key.

### Away from home

Inside your home network, `http://` and the server's IP address are enough. The consoles refuse plain `http://` to any other address, because the key would travel in the open.

To sync from anywhere, give the server an HTTPS address with a proxy such as Caddy or a tunnel such as Cloudflare Tunnel, and use it in `--server`. Publish only the paths that start with `/sync/`: the web page can stay at home.

If your certificate comes from a private authority, put it as `ca.pem` next to `config.ini` on the Wii or the 3DS. The Switch does not have this option.

## 2. The consoles

Download the zip of each console from the [releases page](https://github.com/agarat/dusksync/releases), or [build them](#build-the-apps). Unzip it at the root of the SD card, along with the `config.ini` from the previous step.

### Wii

You need the Homebrew Channel, Nintendont in `apps/Nintendont`, and the game's virtual memory card, which exists after saving once. An SD card or a USB drive works, as long as everything is on the same one.

Open **Dusksync** from the Homebrew Channel. After syncing, press A to play. When you finish, open it again to upload your progress.

**With the Dusksync channel, that is automatic:** open the channel instead, and leaving the game (R + Z + B + D-pad down in Nintendont) returns to Dusksync, which uploads the save. Wait a few seconds between saving and leaving. Build it with `COMMON_KEY=key.bin CERTS=cert.sys consoles/build.sh ...`, using the common key and `/sys/cert.sys` from your own Wii's backup, and install `dusksync-channel.wad` with a WAD manager. Keep the app on the SD card: the channel opens it from there. As with any channel, have a NAND backup first.

- If the last game opened in Nintendont was Twilight Princess, it starts directly. Otherwise its menu appears; choose the game there.
- Cards of up to 8 MB (1019 blocks) work, including one shared by several games. Only this game's save changes.
- If your card has another name, add `save = sd:/saves/name.raw` to `config.ini`.

### New 3DS and New 2DS XL

Install `cias/dusksync.cia` with FBI. The first time that it opens the game, the app installs in the internal memory a small program that uploads your progress while you play; it does not appear on the HOME Menu.

To update, install the new `dusksync.cia` over the old one; the app replaces the other program by itself. If the icon does not change, restart the console.

Open the game from **Dusksync**, not from its own icon. After each save, the notification light tells how the upload goes:

| Light | Meaning |
| --- | --- |
| Pulses blue | It saw your save and is uploading it. It may take up to 10 seconds to start, and lasts about 7 more |
| Stays green for 5 seconds | Your progress is on the server: you can continue on another console |
| Three long red flashes | It could not upload. The save is safe on this console, and it tries again every minute. It turns green when it succeeds |

To know why it was red, open Dusksync again, or read the last result in `3ds/dusksync/background.txt` on the SD card.

`open_game = no` in `config.ini` makes it wait for you to press A. The old 3DS is not supported by the game.

### Switch

The mod goes in `switch/dusklight/mods/`. Open the game: the result appears as a notice, and the mods menu has a **Sync now** button. Turn off the edition's own Cloud Save if you use it, so that only one of them replaces your save.

The notices follow `language` in `config.ini`: `en` or `es`. `auto` is English here.

## If something goes wrong

| Message | What to do |
| --- | --- |
| This save and the one on the server changed separately | Open the server's page, compare them and choose one. Then sync again |
| The server does not accept the key | Copy that console's `config.ini` again |
| The save is from another region | All consoles and `config.toml` must have the same region |
| The server does not answer | Check that it is on, and that `server` in `config.ini` is its address |
| config.ini has a mistake on line N | Correct that line. Names are case-insensitive; comments start with `;` |

To go back to an earlier save, choose it in the history of the server's page. The saves that each console replaced are next to its `config.ini`, from `backup-1`, the most recent, to `backup-5`.

## Build the apps

With Docker and a copy of the [Dusklight edition](https://github.com/Alexgg1014/The-Legend-of-Zelda-Twilight-Princess-Alek-s-Ultimate-NX-Edition), version 1.3.0:

```sh
consoles/build.sh 1.0.0 ../dusklight-edition    # results in dist/
```

Tests: `PYTHONPATH=server:tests python3 -m unittest discover tests` and `consoles/switch/test.sh ../dusklight-edition`.
