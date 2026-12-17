# MultiStonks

Multiplayer for STONKS-9800 0.11.0.5.

## Windows x64 (Steam and GOG)

[Compile the installer](tools/distribution/README.md#full-installer) or [download the ZIP](https://github.com/petervanderhook/multistonks/releases/download/friend-test-228/MultiStonks-228.zip) and extract it. Then run `Multistonks.exe`.

## Linux x64 (native Steam)

[Download the Linux 228 ZIP](https://github.com/petervanderhook/multistonks/releases/download/linux-228/MultiStonks-Linux-228.zip) to join a Windows 228 host. Extract it, open a terminal in the extracted folder and run `bash MultiStonks.sh --launch` with Steam running.

Native Linux updates are manual. [Setup, updates and build instructions](tools/native-bridge/linux/README.md)

## Linux (Steam Proton preview, build 227 only)

[Download the Proton 227.3 ZIP](https://github.com/petervanderhook/multistonks/releases/download/proton-227.3/MultiStonks-Proton-227.3.zip) to join a Windows host running build 227. This experimental client still needs a live Linux playtest.

1. Enable Proton for STONKS-9800 in Steam. Launch the original game once and exit.
2. Extract the ZIP so `Multistonks.sh` and `Multistonks.exe` are directly inside `$HOME/MultiStonks`.
3. In **STONKS-9800 → Properties → General → Launch Options**, enter

   ```bash
   bash "$HOME/MultiStonks/Multistonks.sh" %command%
   ```

4. Press **Play**. If asked, paste the Linux path to the folder containing `STONKS-9800.exe` and `data.win`. Install MultiStonks and enter your username. Choose **Launch → Multiplayer → Join** and enter the host IP and port.

Keep the extracted folder and use the same Steam entry for your saves. Clear Launch Options for singleplayer.

**Updating the Steam script** requires extracting the 227.3 ZIP into the same folder. Launch from Steam and choose **Update multiplayer** if prompted. If Steam opens nothing, run `bash ./Multistonks.sh` in the extracted folder and copy the launch option it prints into Steam. Check your home folder for `MultiStonks-launch-*.log`.

For automatic updates, select **Check for updates** in the installed launcher and enter your GitHub token. Once saved, the launcher checks for signed Proton updates at startup.

## Build 228 checksums

| File | SHA-256 |
| --- | --- |
| `MultiStonks-228.zip` | `e532e807dbca2ca36e00befd32d04e922f872352c31af56e387d6919246b787a` |
| `Multistonks.exe` (Windows) | `b3f88d48be5e82bd2d5afed4872248ad1059f53b56b447565864887ad252ef6c` |
| `MultiStonks-228-dependencies.zip` | `3601bc2600b80dc29d420826643f6b110e243dcade8a6a0a0c512965c0b39bbc` |
| `MultiStonks-Linux-228.zip` | `50cc15fce2f3dd892541cb622511480ad68d3dd187a343f720e7cf4fb9dfd72f` |
