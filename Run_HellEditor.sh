#!/usr/bin/env sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
binary="$root/out/build/linux-hell-editor/bin/HellEditor"
if [ ! -x "$binary" ]; then
    echo "Build the native editor first:" >&2
    echo "  cmake --preset linux-hell-editor" >&2
    echo "  cmake --build --preset linux-hell-editor" >&2
    exit 1
fi
exec "$binary" "$@"
