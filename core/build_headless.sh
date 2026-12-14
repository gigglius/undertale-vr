#!/bin/sh
# builds the headless test runner (Linux). Usage: ./build_headless.sh [extra cflags]
set -e
cd "$(dirname "$0")"
cc -O2 -g -std=c11 -D_GNU_SOURCE -Wall -Wno-misleading-indentation -Wno-unused-function $@ -o ut_headless src/*.c -lm
