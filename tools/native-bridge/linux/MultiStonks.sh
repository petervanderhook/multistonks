#!/usr/bin/env bash
# Native Linux Steam guest. Keep Steam's runtime and arguments intact.
set -euo pipefail
umask 077

fail() {
    printf 'MultiStonks: %s\n' "$1" >&2
    if command -v zenity >/dev/null && [[ -n ${DISPLAY:-} ]]; then
        zenity --error --title=MultiStonks --text="$1" || true
    fi
    exit 1
}

script=$(realpath -e -- "$0")
package=$(dirname -- "$script")
version=228.2
[[ $package != *:* ]] || fail "Choose a MultiStonks folder without a colon."
if (( $# == 0 )); then
    printf 'Steam Launch Options:\nbash %q %%command%%\n' "$script"
    exit 0
fi

# Keep the original Steam launch path stable. A complete, verified release
# becomes visible in one rename. An interrupted download is never selected.
select_release() {
    selected=$package
    current=$version
    local cache="$package/.multistonks-updates" candidate
    [[ -d $cache && ! -L $cache && -O $cache && $(stat -c %a -- "$cache") == 700 ]] || return 0
    while read -r candidate; do
        [[ $candidate =~ ^[1-9][0-9]{0,5}(\.[1-9][0-9]{0,5})?$ ]] || continue
        [[ $candidate != "$version" ]] || break
        [[ -d $cache/$candidate && ! -L $cache/$candidate &&
           -f $cache/$candidate/MultiStonks.sh && -f $cache/$candidate/update.py &&
           -f $cache/$candidate/libmultistonks.so && -f $cache/$candidate/stonks_multiplayer.meow ]] || continue
        selected="$cache/$candidate"
        current=$candidate
        break
    done < <(printf '%s\n' "$version" "$cache"/[0-9]* | sed 's|.*/||' | LC_ALL=C sort -Vr)
}

if [[ $1 == --updated ]]; then
    shift
elif [[ $1 != --native-game ]]; then
    select_release
    updater=(env -u LD_PRELOAD -u LD_LIBRARY_PATH /usr/bin/python3 -I "$selected/update.py" "$package" "$current")
    if [[ $1 == --check-updates ]]; then
        exec "${updater[@]}" "$1"
    fi
    if [[ $1 != --delete-profile ]]; then
        if timeout -k 1 10 "${updater[@]}" --auto; then
            select_release
        else
            printf 'MultiStonks: Using installed Linux build %s.\n' "$current" >&2
        fi
    fi
    if [[ $selected != "$package" ]]; then
        exec bash "$selected/MultiStonks.sh" --updated "$@"
    fi
fi

valid_profile() { [[ $1 =~ ^[a-zA-Z0-9_-]{1,64}$ ]]; }
private_folder() { [[ -d $1 && ! -L $1 && -O $1 && $(stat -c %a -- "$1") == 700 ]]; }
[[ $HOME == /* ]] || fail "Missing home folder."
root="$HOME/.multistonks-native"
if [[ $1 == --delete-profile ]]; then
    [[ $# == 2 && -t 0 ]] && valid_profile "$2" || fail "Run --delete-profile NAME in a terminal."
    home="$root/$2"
    private_folder "$root" && private_folder "$home" &&
        private_folder "$home/.config" && private_folder "$home/.config/STONKS_9800" &&
        private_folder "$home/.config/STONKS_9800/mods" &&
        [[ -f "$home/.config/STONKS_9800/mods/stonks_multiplayer.meow" ]] ||
        fail "No matching MultiStonks profile found."
    exec 9<"$home"
    flock -n 9 || fail "Close the game before deleting this profile."
    printf 'Permanently delete %s, including local saves, settings and player identity?\n' "$2"
    read -r -p 'Type the profile name to confirm: ' answer
    [[ $answer == "$2" ]] || { echo 'Cancelled.'; exit 0; }
    [[ "$home" -ef /proc/self/fd/9 ]] && private_folder "$root" && private_folder "$home" ||
        fail "Profile changed. Try again."
    rm -r --one-file-system -- "$home"
    echo 'Profile deleted.'
    exit 0
fi
[[ -f "$package/libmultistonks.so" && -f "$package/stonks_multiplayer.meow" ]] ||
    fail "Extract the native Linux ZIP into one folder."

# Steam may wrap the binary in a container. Change HOME and the library
# search path only for the game itself, after Steam has set up its runtime.
if [[ $1 == --launch ]]; then
    # Also support starting from a local Steam library on an offline machine.
    folder=${2:-"$HOME/.local/share/Steam/steamapps/common/STONKS-9800"}
    [[ $# -le 2 && -x "$folder/STONKS_9800" ]] || fail "Select the folder containing STONKS_9800."
    export SteamAppId=1539140
    set -- --native-game "$folder/STONKS_9800"
elif [[ $1 != --native-game ]]; then
    prefix=()
    while (( $# )); do
        if [[ ${1##*/} == STONKS_9800 ]]; then
            exec "${prefix[@]}" bash "$script" --native-game "$@"
        fi
        prefix+=("$1")
        shift
    done
    fail "Use the native Linux version of STONKS-9800 with %command%."
fi
shift
[[ $# -gt 0 && ${1##*/} == STONKS_9800 ]] || fail "Steam game command missing."
game=$(realpath -e -- "$1") || fail "Could not locate STONKS-9800."
shift
folder=$(dirname -- "$game")
# Native Steam build 27190177. Never load the bridge into an unknown runner.
verify() {
    local digest
    digest=$(sha256sum < "$1") && [[ ${digest%% *} == "$2" ]] ||
        fail "Unsupported STONKS-9800 build. Check for a matching native MultiStonks update."
}
verify "$game" bb3d827c1e3f94147a4e2d192f9f9c1eada925000eb8f769eaa7556689bde30c
verify "$folder/assets/game.unx" c7449ec8ffd1625eae4d7b41f0957e1da7196d19b63ccb13cf166f4f1ab18041

profile=${MULTISTONKS_PROFILE-default}
valid_profile "$profile" || fail "Use 1-64 letters, numbers, underscores or hyphens for the profile."
home="$root/$profile"
mods="$home/.config/STONKS_9800/mods"
new_profile=false
[[ -e $home ]] || new_profile=true
for path in "$root" "$home" "$home/.config" "$home/.config/STONKS_9800" "$mods" \
            "$home/.steam" "$home/.steam/sdk64" "$home/.steam/runtime"; do
    if [[ ! -e $path ]]; then mkdir -- "$path" || fail "Cannot create a private MultiStonks folder."; fi
    private_folder "$path" ||
        fail "MultiStonks requires private profile folders owned by you."
done
exec 9<"$home"
flock -n 9 || fail "This multiplayer profile is already running."
if [[ $new_profile == true ]]; then
    (set -C; printf '%s\n' '[global]' 'vol_music="0.200000"' 'vol_sound="0.500000"' > "$home/.config/STONKS_9800/settings.ini")
fi

# Replace only the generated mod and its enablement in this dedicated profile.
temp=$(mktemp -d "$mods/.install.XXXXXXXX")
trap 'rm -f -- "$temp/stonks_multiplayer.meow" "$temp/mods_config.json"; rmdir -- "$temp"' EXIT
cp -- "$package/stonks_multiplayer.meow" "$temp/stonks_multiplayer.meow"
printf '%s\n' '{"schema_version":3,"mods":[{"name":"stonks_multiplayer","enabled":true,"description":"","author":"","path":"mods/stonks_multiplayer.meow"}]}' > "$temp/mods_config.json"
mv -fT -- "$temp/stonks_multiplayer.meow" "$mods/stonks_multiplayer.meow"
mv -fT -- "$temp/mods_config.json" "$mods/mods_config.json"
rmdir -- "$temp"
trap - EXIT

# Expose only the two legacy libraries required by the game. Putting the
# whole Scout directory ahead of Mint's system libraries breaks the loader.
runtime="$HOME/.steam/root/steamapps/common/SteamLinuxRuntime/steam-runtime/lib/x86_64-linux-gnu"
for lib in libssl.so.1.0.0 libcrypto.so.1.0.0; do
    if [[ -f "$runtime/$lib" ]]; then ln -sfT -- "$runtime/$lib" "$home/.steam/runtime/$lib"; fi
done
if [[ -f "$HOME/.steam/sdk64/steamclient.so" ]]; then
    ln -sfT -- "$HOME/.steam/sdk64/steamclient.so" "$home/.steam/sdk64/steamclient.so"
fi
export LD_LIBRARY_PATH="$package:$folder/assets:$home/.steam/runtime${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export HOME="$home" XDG_CONFIG_HOME="$home/.config" MULTISTONKS_PROFILE="$profile"
cd -- "$folder"
exec "$game" "$@"
