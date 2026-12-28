#!/bin/bash
# Tests of the mod on a PC. Usage: test.sh folder-of-the-Dusklight-edition
set -euo pipefail
cd "$(dirname "$0")"; save="$1/mods/cross_save"; out=$(mktemp -d); trap 'rm -r "$out"' EXIT
gcc -O1 -w -c "$save/third_party/miniz/miniz.c" -o "$out/miniz.o"
g++ -std=c++20 -Wall -Wextra -g -fsanitize=address,undefined -I. -I"$save" test.cpp sync.cpp \
	"$save"/core/{dusksave,json,sha256}.cpp "$out/miniz.o" -o "$out/test"
"$out/test"
