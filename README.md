[Download the Proton preview ZIP](https://github.com/petervanderhook/multistonks/releases/download/proton-227.3/MultiStonks-Proton-227.3.zip) or [compile the installer](tools/distribution/README.md#full-installer).

# MultiStonks for Steam Proton

Experimental Linux client for Windows hosts running MultiStonks 227. Live Proton gameplay is unverified.

1. Enable Proton for STONKS-9800 0.11.0.5 in Steam. Launch the unmodified game once and exit.
2. Extract the ZIP so that `Multistonks.sh` and `Multistonks.exe` are together in `$HOME/MultiStonks`.
3. In Steam, open **STONKS-9800 → Properties → General → Launch Options** and enter

   ```bash
   bash "$HOME/MultiStonks/Multistonks.sh" %command%
   ```

4. Press **Play**. If setup asks for the game folder, paste the full Linux path to the directory containing `STONKS-9800.exe` and `data.win`. Install and enter your username. Choose **Launch → Multiplayer → Join** and enter the host IP and port.

Keep the extracted folder and reuse the same Steam entry for your saves. Clear Launch Options to play singleplayer.

If Steam opens nothing, open a terminal in the extracted folder and run `bash ./Multistonks.sh`. Copy the launch option it prints into Steam. If the script detects a launch failure, look for `MultiStonks-launch-*.log` in your home folder.

## Automatic updates

For Linux path support and the new Steam launch script, update the extracted folder manually once. Extract the newer ZIP into the same folder, start the game through Steam and choose **Update multiplayer**.

In the installed launcher, select **Check for updates** and enter your GitHub token for private builds. After the token is saved, the launcher checks for signed Proton releases at startup. Right-click **Check for updates** to forget the token.

## Proton 227.3 checksums

| File | SHA-256 |
| --- | --- |
| `MultiStonks-Proton-227.3.zip` | `1778e8347066b941af1c7dc550160e1cc60425fad3751fd13fc4e227cb074dd2` |
| `Multistonks.exe` | `57816635db743946dc5aef624abb8a234a57612cb0b8b24a3cb2c93c712c2efe` |
| `MultiStonks-227-dependencies.zip` | `3601bc2600b80dc29d420826643f6b110e243dcade8a6a0a0c512965c0b39bbc` |
