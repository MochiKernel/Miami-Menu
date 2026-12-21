#!/bin/sh
# Build miami-menu.elf. Needs ps5-payload-sdk (PS5_PAYLOAD_SDK, default /opt/ps5-payload-sdk).
set -e
cd "$(dirname "$0")"
SDK="${PS5_PAYLOAD_SDK:-/opt/ps5-payload-sdk}"
"$SDK/bin/prospero-clang" -Wall -Wextra -Wno-unused-function -O2 -o miami-menu.elf src/sandbox.c
