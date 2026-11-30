#!/usr/bin/env sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app="$root/Artifacts/AtomicEditor"
editor="$app/AtomicEditor"

if [ "$(uname -s)" != Linux ]; then
    echo "This launcher currently supports Linux only." >&2
    exit 1
fi
if [ ! -x "$editor" ]; then
    echo "The packaged AtomicEditor executable has not been built." >&2
    echo "From the repository root, run:" >&2
    echo "  ./Build_AtomicEditor.sh --nonet --noexamples --noclean" >&2
    exit 1
fi
if [ ! -f "$app/Resources/EditorData/AtomicEditor/EditorScripts/AtomicEditor/main.js" ]; then
    echo "Packaged editor scripts are missing. Re-run Build_AtomicEditor.sh." >&2
    exit 1
fi
if command -v ldd >/dev/null 2>&1; then
    dependencies=$(ldd "$editor" 2>&1) || {
        printf '%s\n' "$dependencies" >&2
        exit 1
    }
    if printf '%s\n' "$dependencies" | grep -q 'not found'; then
        printf '%s\n' "$dependencies" | grep 'not found' >&2
        echo "Missing editor runtime libraries. Run setup-legacy-cef.sh and source .compat/cef-gconf/env.sh." >&2
        exit 1
    fi
fi
if [ "${1-}" = --check ]; then
    echo "Packaged AtomicEditor executable, scripts and linked libraries found."
    echo "This is a dependency check, not a graphical runtime test."
    exit 0
fi
if [ -z "${DISPLAY-}" ]; then
    echo "No X11 DISPLAY set. Run from a desktop terminal (XWayland is acceptable)." >&2
    exit 1
fi
cd "$app"
exec "$editor" "$@"
