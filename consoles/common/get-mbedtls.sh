#!/bin/bash
# Downloads mbedTLS and checks it. Usage: get-mbedtls.sh folder
set -euo pipefail
version=3.6.8 sum=bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b
mkdir -p "$1"; cd "$1"; [ -d mbedtls ] && exit
curl -sSfLo mbedtls.tar.bz2 "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-$version/mbedtls-$version.tar.bz2"
echo "$sum  mbedtls.tar.bz2" | sha256sum -c --quiet
tar xjf mbedtls.tar.bz2; mv "mbedtls-$version" mbedtls; rm mbedtls.tar.bz2
