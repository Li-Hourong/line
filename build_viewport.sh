#!/bin/bash
set -eu

mkdir -p build
gcc -std=c11 -g -O0 -DVIEWPORT_DEMO viewport.c sk_tui.c -o build/viewport-demo
