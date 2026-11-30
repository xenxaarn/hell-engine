#!/usr/bin/env sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$root"
case "$(uname -s)" in
    Darwin) node="$root/Build/Mac/node/node" ;;
    Linux) node="$root/Build/Linux/node/node" ;;
    MSYS_NT*|MINGW*) node="$root/Build/Windows/node/node.exe" ;;
    *) echo "Unsupported build host: $(uname -s)" >&2; exit 1 ;;
esac
exec "$node" "$root/Build/Scripts/Bootstrap.js" buildeditor "$@"
