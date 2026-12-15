# MultiStonks

Multiplayer for STONKS-9800 0.11.0.5.

## Windows x64 (Steam and GOG)

[Compile the installer](tools/distribution/README.md#full-installer) or [download the ZIP](https://github.com/petervanderhook/multistonks/releases/download/friend-test-227/MultiStonks-227.zip) and extract it. Then run `Multistonks.exe`.

## Linux (Steam Proton preview)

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

## Build 227 checksums

| File | SHA-256 |
| --- | --- |
| `MultiStonks-227.zip` | `efbbf0a7df01cb6d5f5d212b2cff16b0df1c39acb9316398b2370bd75a5b13aa` |
| `Multistonks.exe` (Windows) | `32d059e022d50ad4716cdb1f9d074c7199febe740d7ffb03e6bc18a5d9f7268a` |
| `MultiStonks-227-dependencies.zip` | `3601bc2600b80dc29d420826643f6b110e243dcade8a6a0a0c512965c0b39bbc` |
| `MultiStonks-Proton-227.3.zip` | `1778e8347066b941af1c7dc550160e1cc60425fad3751fd13fc4e227cb074dd2` |
| `Multistonks.exe` (Proton) | `57816635db743946dc5aef624abb8a234a57612cb0b8b24a3cb2c93c712c2efe` |
