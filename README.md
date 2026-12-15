[Download the Proton preview ZIP](https://github.com/petervanderhook/multistonks/releases/download/proton-227.1/MultiStonks-Proton-227.1.zip) or [compile the installer](tools/distribution/README.md#full-installer).

# MultiStonks for Steam Proton

Experimental Linux client for Windows hosts running MultiStonks 227. Live Proton gameplay is unverified.

1. Enable Proton for STONKS-9800 0.11.0.5 in Steam. Launch the unmodified game once and exit.
2. Extract the ZIP so that `Multistonks.sh` and `Multistonks.exe` are together in `$HOME/MultiStonks`.
3. In Steam, open **STONKS-9800 → Properties → General → Launch Options** and enter

   ```bash
   bash "$HOME/MultiStonks/Multistonks.sh" %command%
   ```

4. Press **Play**, install, and enter your username. Choose **Launch → Multiplayer → Join** and enter the host IP and port.

Keep the extracted folder and reuse the same Steam entry for your saves. Clear Launch Options to play singleplayer.

## Automatic updates

Proton 227.1 needs one manual upgrade to 227.2 or later. Extract the newer ZIP into the same folder, start the game through Steam and choose **Update multiplayer**.

In the installed launcher, select **Check for updates** and enter your GitHub token for private builds. After the token is saved, the launcher checks for signed Proton releases at startup. Right-click **Check for updates** to forget the token.

## Proton 227.1 checksums

| File | SHA-256 |
| --- | --- |
| `MultiStonks-Proton-227.1.zip` | `83b52b21d13cb18e81331cabb7effb6bbbd5b98ac0dda86ed29110c187268844` |
| `Multistonks.exe` | `67fcda9e62f2f938de4cb803bf0c9b7fc5d2f1f6b08f698279fe761e21d490ce` |
| `MultiStonks-227-dependencies.zip` | `3601bc2600b80dc29d420826643f6b110e243dcade8a6a0a0c512965c0b39bbc` |
