#!/usr/bin/env bash
# Run once in a terminal without arguments to print the Steam launch option.
set -euo pipefail

fail() {
    printf 'MultiStonks: %s\n' "$1" >&2
    # Steam can hide stderr. Save only our own short diagnostic, never the
    # Steam arguments, environment or game log.
    local report
    if report=$(mktemp -- "$HOME/MultiStonks-launch-XXXXXX.log" 2>/dev/null); then
        printf '%s\n' "$1" > "$report"
    fi
    if command -v zenity >/dev/null && [[ -n ${DISPLAY:-}${WAYLAND_DISPLAY:-} ]]; then
        zenity --error --title=MultiStonks --text="$1" || true
    elif command -v notify-send >/dev/null; then
        notify-send MultiStonks "$1" || true
    fi
    exit 1
}

script=$(realpath -e -- "$0") || fail "Cannot locate the MultiStonks launch script."
package=$(dirname -- "$script")
launcher="$package/Multistonks.exe"
[[ -f "$launcher" && -f "$package/package.json" && -f "$package/payload/StonksMultiplayer.dll" ]] ||
    fail "Extract the complete Proton ZIP before launching."
if (( $# == 0 )); then
    printf 'Steam Launch Options:\nbash %q %%command%%\n' "$script"
    exit 0
fi

# Leave Steam's runtime, Proton version and game prefix intact. Never
# forward game arguments as installer switches or evaluate shell text.
prefix=()
proton=false
shopt -s nocasematch
for arg in "$@"; do
    path=${arg//\\//}
    case "${path##*/}" in
        proton) proton=true ;;
        STONKS-9800.exe)
            [[ $proton == true ]] || fail "Select Proton in the game's Steam compatibility settings."
            if [[ $path == Z:/* ]]; then path=${path:2}; fi
            game=$(realpath -e -- "$path") || fail "Steam could not locate STONKS-9800.exe."
            folder=$(dirname -- "$game")
            [[ -f "$game" && -f "$folder/data.win" ]] || fail "The Steam game folder is incomplete."
            "${prefix[@]}" "$launcher" --proton-game "Z:${folder//\//\\}" ||
                fail "Steam or Proton exited with code $?. Check the Proton version and launch options."
            exit 0
            ;;
    esac
    prefix+=("$arg")
done
fail "Use this script in STONKS-9800 Steam launch options followed by %command%."
