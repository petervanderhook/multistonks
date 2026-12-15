#!/usr/bin/env bash
# Steam launch options: bash "/absolute/path/to/Multistonks.sh" %command%
set -euo pipefail

fail() {
    printf 'MultiStonks: %s\n' "$1" >&2
    if command -v zenity >/dev/null && [[ -n ${DISPLAY:-}${WAYLAND_DISPLAY:-} ]]; then
        zenity --error --title=MultiStonks --text="$1" || true
    fi
    exit 1
}

package=$(dirname -- "$(realpath -e -- "$0")")
launcher="$package/Multistonks.exe"
[[ -f "$launcher" && -f "$package/package.json" ]] || fail "Extract the complete Proton ZIP before launching."

# Leave Steam's runtime, Proton version and game prefix intact. Never
# forward game arguments as installer switches or evaluate shell text.
prefix=()
proton=false
for arg in "$@"; do
    case "${arg##*/}" in
        proton) proton=true ;;
        STONKS-9800.exe)
            [[ $proton == true ]] || fail "Select Proton in the game's Steam compatibility settings."
            game=$(realpath -e -- "$arg") || fail "Steam could not locate STONKS-9800.exe."
            folder=$(dirname -- "$game")
            [[ -f "$game" && -f "$folder/data.win" ]] || fail "The Steam game folder is incomplete."
            exec "${prefix[@]}" "$launcher" --proton-game "Z:${folder//\//\\}"
            ;;
    esac
    prefix+=("$arg")
done
fail "Use this script in STONKS-9800 Steam launch options followed by %command%."
