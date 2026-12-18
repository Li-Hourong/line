#!/bin/sh
set -eu

cd "$(dirname "$0")"
exec make MODE=debug demo "$@"
