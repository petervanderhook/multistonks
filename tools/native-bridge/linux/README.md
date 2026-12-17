# Native Linux client for Steam

Use the native Steam client for STONKS-9800 Linux build 27190177 to join a Windows host running the same MultiStonks build. Hosting requires Windows. Short sales, corporate actions, chart history and recovery are still in development.

## Play on Mint

Install the native game and Steam Linux Runtime 1.0. With Steam running, open a terminal in the extracted folder and run

```sh
bash MultiStonks.sh --launch
```

For another Steam library, append the quoted folder containing `STONKS_9800`.

Choose **Multiplayer → Join → Add server**, enter the server name, IPv4 address and port, then **Save server**. Enter your name, select the saved server and click **Join server**. To import a host's settings, put `host.json` in your profile folder and choose **Import**.

In **Mail → Contacts**, select a player and choose **Call**. Press and hold **Hold mic** to speak. Voice input requires X11.

Rejoin with the same profile to resume your character. If the save fails verification, try **Restore character** again. **Start over → Confirm retirement** permanently retires the old character and lets you choose new perks in an empty slot.

The launcher uses `~/.multistonks-native/default` for multiplayer saves and private credentials. To use a different profile, run `MULTISTONKS_PROFILE=Alex bash MultiStonks.sh --launch`. Use separate profiles for different worlds at the same address. Launch normally from Steam for singleplayer.

To permanently delete a profile and its local files, close the game and run `bash MultiStonks.sh --delete-profile Alex`. Replace `Alex` with the profile name (`default` if you never set one) and type it again to confirm.

## Update on Linux

Starting with Linux 228.1, the launcher installs signed native Linux updates automatically. If GitHub is unavailable, it starts the installed version. To check without starting the game, run `bash MultiStonks.sh --check-updates`.

If you have Linux 228, [download 228.1](https://github.com/petervanderhook/multistonks/releases/download/linux-228.1/MultiStonks-Linux-228.1.zip) once and extract it into the same folder. Keep using the same profile. Saves stay in `~/.multistonks-native`.

Updates require Python 3 and `python3-cryptography`. Both come with Linux Mint 22.3 Xfce.

## Build

Build from the repository root with CMake 3.22+, a C++20 compiler and the full Mbed TLS 4.1.2 release archive extracted locally. On Mint, install `libsdl2-dev`, `libx11-dev` and `libxres-dev` for voice calls.

```sh
cmake -S tools/native-bridge/linux -B build/linux -DMBEDTLS_ROOT=/path/to/mbedtls-4.1.2 -DCMAKE_BUILD_TYPE=Release
cmake --build build/linux --parallel
cmake --install build/linux --prefix build/MultiStonks
```

Keep the files in `build/MultiStonks` together.
