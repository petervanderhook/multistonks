# MultiStonks

Multiplayer for STONKS-9800 0.11.0.5.

## Windows x64 (Steam and GOG)

[Compile the installer](tools/distribution/README.md#full-installer) or [download the ZIP](https://github.com/petervanderhook/multistonks/releases/download/friend-test-227/MultiStonks-227.zip) and extract it. Then run `Multistonks.exe`.

## Linux (Steam Proton preview)

[Download the Proton 227.2 ZIP](https://github.com/petervanderhook/multistonks/releases/download/proton-227.2/MultiStonks-Proton-227.2.zip) to join a Windows host running build 227. This experimental client still needs a live Linux playtest.

1. Enable Proton for STONKS-9800 in Steam. Launch the original game once and exit.
2. Extract the ZIP so `Multistonks.sh` and `Multistonks.exe` are directly inside `$HOME/MultiStonks`.
3. In **STONKS-9800 → Properties → General → Launch Options**, enter

   ```bash
   bash "$HOME/MultiStonks/Multistonks.sh" %command%
   ```

4. Press **Play**, install MultiStonks, and enter your username. Choose **Launch → Multiplayer → Join** and enter the host IP and port.

Keep the extracted folder and use the same Steam entry for your saves. Clear Launch Options for singleplayer.

**Updating from 227.1** requires one manual upgrade. Extract the new ZIP into the same folder, launch from Steam and choose **Update multiplayer**.

For automatic updates, select **Check for updates** in the installed launcher and enter your GitHub token. Once saved, the launcher checks for signed Proton updates at startup.

## Build 227 checksums

| File | SHA-256 |
| --- | --- |
| `MultiStonks-227.zip` | `efbbf0a7df01cb6d5f5d212b2cff16b0df1c39acb9316398b2370bd75a5b13aa` |
| `Multistonks.exe` (Windows) | `32d059e022d50ad4716cdb1f9d074c7199febe740d7ffb03e6bc18a5d9f7268a` |
| `MultiStonks-227-dependencies.zip` | `3601bc2600b80dc29d420826643f6b110e243dcade8a6a0a0c512965c0b39bbc` |
| `MultiStonks-Proton-227.2.zip` | `2b8ee3032326bec7a9d4998d5640d7e7f86cc8c43d022eb7269142784472dde4` |
| `Multistonks.exe` (Proton) | `2133f5760ed12d7e641358c847bd709422f19c196b6415520dad4c570e34b76e` |
