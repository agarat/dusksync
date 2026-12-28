#!/bin/bash
# Builds the three apps into dist/, one folder per SD card. Needs Docker.
# Usage: build.sh version folder-of-the-Dusklight-edition
set -euo pipefail
version=$1 dusk=$(realpath "$2")
cd "$(dirname "$0")/.."; tools=$PWD/build/tools; mkdir -p "$tools" build/logs; rm -rf dist; mkdir dist
PPC=devkitpro/devkitppc@sha256:04bab308c032848c1ca5a09c02b4aaa4d505efd7996aab05b9a4eb15231b2868
ARM=devkitpro/devkitarm@sha256:a998edf6b06416b5c053edbcd879abfa22b1b88e9cd3f267f5c4ee9fec71a93a
A64=devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282

tool() { # name url sha256 path-inside-the-zip
	[ -x "$tools/$1" ] || { curl -sSfLo "$tools/$1.zip" "$2"; unzip -pq "$tools/$1.zip" "$4" > "$tools/$1"; chmod +x "$tools/$1"; rm "$tools/$1.zip"; }
	echo "$3  $tools/$1" | sha256sum -c --quiet
}
tool makerom https://github.com/3DSGuy/Project_CTR/releases/download/makerom-v0.19.0/makerom-v0.19.0-ubuntu_x86_64.zip \
	871b7bbdcd066c4820268f1c14cbc463a86b74d56288b81eafa18977b9ea4486 makerom
tool bannertool https://github.com/diasurgical/bannertool/releases/download/1.2.0/bannertool.zip \
	f1f73965c5154392fe29868d0fbad5da74c8f53fd30eeeca04c803f00b083125 linux-x86_64/bannertool
consoles/common/get-mbedtls.sh build

run() { docker run --rm --network none -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD":/w -v "$dusk":/dusk:ro -w "/w/$1" --entrypoint bash "$2" -lc "$3"; }

wii() {
	run consoles/wii $PPC "make clean && make -j4 VERSION=$version" && wii_fits
	out=dist/wii/apps/dusksync; mkdir -p $out
	cp consoles/wii/{boot.dol,icon.png,LICENSE-dolboot.txt} build/mbedtls/LICENSE $out; mv $out/LICENSE $out/LICENSE-mbedtls.txt
	sed "s/@VERSION@/$version/" consoles/wii/meta.xml > $out/meta.xml
}

# Raise it in every release: it is how the 3DS, and the app with its background process, tell an update.
title_version=1027

# The Homebrew Channel refuses a program that ends higher in memory. Dolphin does not check it.
wii_fits() {
	python3 - consoles/wii/boot.dol <<'P'
import struct, sys
header = struct.unpack(">54I", open(sys.argv[1], "rb").read(216))
start, end = min(filter(None, header[18:36])), max(a + s for a, s in zip(header[18:36], header[36:54]))
if start < 0x80003400 or end > 0x81330000 - 1 - 1024:
    raise SystemExit(f"boot.dol: {start:#x} to {end:#x} is outside of what the Homebrew Channel loads")
P
}

channel() {
	run consoles/wii-channel $PPC "make clean && make"
	# Two files of the Wii that this project does not include: the common key (16 bytes) and /sys/cert.sys
	[ -f "${COMMON_KEY:-}" ] && [ -f "${CERTS:-}" ] || { echo "without COMMON_KEY and CERTS, the channel is not packed"; return 0; }
	mkdir -p dist/wii/WAD
	(cd consoles/wii-channel; python3 pack.py channel.dol "$CERTS" "$COMMON_KEY" ../../art/channel.wav logo.png icon.png ../../dist/wii/WAD/dusksync-channel.wad)
}

ds() {
	run consoles/3ds $ARM "make clean && make -j4 VERSION=$version TITLE_VERSION=$title_version"
	run consoles/3ds ubuntu:24.04 '../../build/tools/makerom -f ncch -o build/background.cxi -target t -exefslogo -rsf background.rsf -elf background.elf'
	python3 consoles/3ds/encrypt.py consoles/3ds/build/background.cxi
	mkdir -p consoles/3ds/build/romfs
	run consoles/3ds ubuntu:24.04 'PATH=$PATH:/w/build/tools
		makerom -f cia -o build/romfs/background.cia -target t -ignoresign -ver '$title_version' -content build/background.cxi:0:0 &&
		bannertool makebanner -i banner.png -a sound.wav -o build/banner.bnr &&
		makerom -f cia -o build/dusksync.cia -target t -exefslogo -rsf app.rsf -elf app.elf -icon app.smdh -banner build/banner.bnr -ver '$title_version
	python3 - <<'P'
import re
title = re.search(r"BACKGROUND 0x([0-9A-F]{16})ULL", open("consoles/3ds/source/net.h").read())[1]
background = open("consoles/3ds/build/romfs/background.cia", "rb").read()
if bytes.fromhex(title) not in background:
    raise SystemExit(f"net.h: {title} is not the title of background.cia")
if background not in open("consoles/3ds/build/dusksync.cia", "rb").read():
    raise SystemExit("dusksync.cia does not carry background.cia")
P
	mkdir -p dist/3ds/cias; cp consoles/3ds/build/dusksync.cia dist/3ds/cias/
}

switch() {
	mkdir -p build/switch; sed "s/@VERSION@/$version/" consoles/switch/mod.json > build/switch/mod.json
	run . $A64 "cmake -S consoles/switch -B build/switch -G Ninja -DDUSK_DIR=/dusk -DMOD_JSON=/w/build/switch/mod.json -DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_TOOLCHAIN_FILE=/dusk/platforms/switch/cmake/SwitchArm64Mod.toolchain.cmake && cmake --build build/switch"
	out=dist/switch/switch/dusklight/mods; mkdir -p $out; cp build/switch/mods/dusksync.dusk $out/
}

for part in wii channel ds switch; do (set -e; $part) > build/logs/$part.log 2>&1 & done
failed=0
for job in $(jobs -p); do wait "$job" || failed=1; done
if [ $failed = 1 ]; then tail -qn 25 build/logs/*.log | cut -c1-300; exit 1; fi
for console in wii 3ds switch; do
	(cd dist/$console && python3 -m zipfile -c ../dusksync-$console-$version.zip ./*)
done
(cd dist && sha256sum ./*.zip | tee SHA256SUMS)
