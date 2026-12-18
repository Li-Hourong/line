#!/bin/bash
set -eu

mkdir -p build
gcc -std=c11 -g -O0 viewport_list.c viewport.c screen.c sk_tui.c input.c main.c -o build/viewport-demo
