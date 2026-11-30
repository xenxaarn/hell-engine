#!/usr/bin/env bash
set -euo pipefail

repo=${1:-$PWD}
repo=$(cd -- "$repo" && pwd -P)
cef="$repo/Submodules/CEF/Linux/Release/libcef.so"
if [[ $(uname -s) != Linux || $(uname -m) != x86_64 ]]; then
    echo 'This helper supports glibc Linux x86-64 only.' >&2
    exit 1
fi
if ! getconf GNU_LIBC_VERSION >/dev/null 2>&1; then
    echo 'A glibc-based Linux system is required; musl is not supported.' >&2
    exit 1
fi
if [[ ! -f "$cef" ]]; then
    echo 'Run from the engine repository after:' >&2
    echo '  git submodule update --init Submodules/CEF' >&2
    exit 1
fi
for tool in curl sha256sum ar tar xz ldd mktemp install; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "Missing tool: $tool" >&2
        exit 1
    fi
done

compat="$repo/.compat/cef-gconf"
libdir="$compat/lib"
mkdir -p -- "$libdir"
if [[ -L "$compat" || -L "$libdir" ]]; then
    echo 'Refusing a symlinked compatibility destination.' >&2
    exit 1
fi
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT

fetch_library() {
    local filename=$1 sha=$2 pool=$3 soname=$4 realname=$5
    local deb="$scratch/$filename"
    curl --fail --show-error --silent --location --proto '=https' --proto-redir '=https' \
        --retry 3 "https://deb.debian.org/debian/pool/main/$pool/$filename" -o "$deb"
    printf '%s  %s\n' "$sha" "$deb" | sha256sum --check --status
    mkdir -p "$scratch/unpacked"
    ar p "$deb" data.tar.xz | tar --extract --xz --file=- --no-same-owner \
        --directory="$scratch/unpacked" \
        "./usr/lib/x86_64-linux-gnu/$soname" \
        "./usr/lib/x86_64-linux-gnu/$realname"
    install -m 644 "$scratch/unpacked/usr/lib/x86_64-linux-gnu/$realname" "$libdir/$realname"
    ln -sfn -- "$realname" "$libdir/$soname"
}

fetch_library libgconf-2-4_3.2.6-8_amd64.deb \
    0fad57869b4074899625e2747afefbf32318224ede8e17c59d0ed2a703d0f095 \
    g/gconf libgconf-2.so.4 libgconf-2.so.4.1.5
fetch_library libdbus-glib-1-2_0.112-3_amd64.deb \
    1cddce2ec5231fcfc12eb9daaa5a99bcdbe69373bff5362d9e38e54153d552fd \
    d/dbus-glib libdbus-glib-1.so.2 libdbus-glib-1.so.2.3.5

printf 'export LD_LIBRARY_PATH=%q"${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"\n' "$libdir" > "$compat/env.sh"

if ! dependencies=$(LD_LIBRARY_PATH="$libdir${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ldd "$cef" 2>&1); then
    printf '%s\n' "$dependencies" >&2
    exit 1
fi
if grep -q 'not found' <<< "$dependencies"; then
    echo 'GConf compatibility files are ready, but other CEF libraries are missing:' >&2
    grep 'not found' <<< "$dependencies" >&2
    echo 'Install those remaining dependencies using your distribution package manager.' >&2
    exit 1
fi
printf 'CEF shared-library dependencies resolve. Runtime: %s\n' "$libdir"
printf 'Run these in a Bash subshell from the repository root:\n\n'
printf '(\n  source .compat/cef-gconf/env.sh\n'
printf '  ATOMIC_BUILD_JOBS=4 ./Build_AtomicEditor.sh --nonet --noexamples --noclean &&\n'
printf '  ./Run_AtomicEditor.sh --check &&\n'
printf '  ./Run_AtomicEditor.sh --log-std\n)\n\n'
echo 'This supplies old compatibility libraries; it does not modernize or secure Chromium 52.'
