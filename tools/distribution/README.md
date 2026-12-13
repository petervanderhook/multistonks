# Windows installer and build instructions

## Friend test 214

Use `MultiStonks-friend-test-216-win-x64.zip` with Steam or GOG 0.11.0.5.
The default folder is `%LOCALAPPDATA%\MultiStonks-01105`. Updates from 208 keep existing saves.
Extract the whole archive before running `Multistonks.exe`. Read
`FRIEND_TEST.txt` for setup and LAN play. All players need the same build.

After installation or update, choose whether to create a desktop shortcut
and launch MultiStonks. **Play** automatically creates the first profile.
News and Inbox default to All and select the oldest pending message. Expired keeps its newest-first archive. Scroll Contacts or the shared IRC channel with the mouse wheel. Stonk Forum shows the top three online players in five categories. The host keeps daily net worth samples in memory for up to 365 in-game days. Restarting the host clears the graph.

The launcher remembers the last profile you created or played. If you see
**Saved identity rejected** after the host starts a new world, close the game
and choose **New profile** in the launcher. Keep the old profile for its world.

If character creation was interrupted before selecting a slot, join the same
IP and port with the same profile to resume setup. Select **New profile**
for a different world, even when it runs at the previous address.

New hosts default to 200 slots including the host. Choose 3, 4 or 8 for a smaller
world. Existing worlds keep their saved capacity. Contacts and IRC use a scrolling list that hides empty slots. The 200-slot option has been checked with simulated players.
Live performance at capacity is unknown.

On a trusted LAN, choose **Host → All interfaces**. Guests enter the IP and
port in **Join**. Any reachable guest can take a free slot without a code.
The initial TLS connection does not authenticate the host. Returning players
use **Load Game** and a private credential stored with their profile.

## Automatic updates

Install build 210 or newer once. Open **GitHub updates** in the installed launcher.
Create a fine-grained GitHub token limited to `petervanderhook/multistonks`
with read-only **Contents** permission. Paste it only into the masked field
and choose **Enable and check**. The account needs access to this private repo.
If GitHub does not offer this repository, use the manual ZIP update.

Windows protects the saved GitHub token for your Windows account. Use **Check now**
with the field empty to reuse it. Pasting a new token replaces the saved one
only after GitHub accepts it. **Disable and forget**
removes it. On startup the launcher checks private friend-test releases,
verifies the installer ZIP against the embedded RSA public key and updates
while the game is closed. A failed check leaves Play available. If a file
replacement fails, rerun the same build's extracted installer to resume.

Publishers sign the final Windows ZIP with `tools/distribution/sign-release.ps1 -Archive <zip>`
under the original signing account. Attach the ZIP, its detached `.zip.sig`
and the matching dependency sources to the same release before publishing.

## Build from source

Use the tagged source on Windows x64 with PowerShell 7, Visual Studio 2022
C++ Build Tools, the Windows SDK, CMake and the .NET Framework 4 compiler.
Use a short checkout path. Run these commands in the repository root.
Extract the matching dependency sources ZIP into `tools/native-bridge/build/deps`.
It includes the Mbed TLS source distribution and the YYToolkit SDK plus
the sources for the two loader projects.

```powershell
$d = 'tools/native-bridge/build/deps'
Expand-Archive "$d/yytk-d5cc007.zip" "$d/sdk"
cmake -E chdir $d cmake -E tar xjf mbedtls-4.1.2.tar.bz2
cmake -S "$d/mbedtls-4.1.2" -B "$d/mbedtls-build" -G "Visual Studio 17 2022" -A x64 -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF -DGEN_FILES=OFF -DMBEDTLS_FATAL_WARNINGS=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL
cmake --build "$d/mbedtls-build" --config Release --parallel 4
./tools/native-bridge/build.ps1 -CheckCompatibility
```

To check the native clock, save callbacks, daily processing and UI addresses,
run the following with Node.js against both original games.

```powershell
node tools/native-bridge/compatibility/check-01105.cjs 'C:\path\to\SteamGame' 'C:\path\to\GogGame'
```

The older experimental constructor probe and its compiled-static catalog still
target earlier builds. Keep that developer-only probe disabled on 0.11.0.5.
The friend build uses the native character picker.

The installer uses unmodified x64 binaries from
[Aurie v2.0.2](https://github.com/AurieFramework/Aurie/releases/tag/v2.0.2)
and [YYToolkit v5.0.0c](https://github.com/AurieFramework/YYToolkit/releases/tag/v5.0.0c).
Place `AurieCore.dll`, `AuriePatcher.exe` and `YYToolkit.dll` in
`tools/native-bridge/build/deps/loaders`. You can also copy these three files
from the installer archive's `payload` folder. The build checks their SHA-256
digests. The YYToolkit runtime revision is 86c133d and the compile-time SDK
revision is d5cc007. The dependency archives include their upstream build files.

```powershell
./tools/distribution/build.ps1 -OutputDirectory tools/native-bridge/build/package-test -Version friend-test-216 -Release
```

The release option removes the local checkout prefix from source filenames
in read-only diagnostic data in the packaged mod DLL. The package excludes
game assets, profiles, credentials and logs.

`Multistonks.exe` provides setup and a multiplayer save profile chooser.
Setup verifies the supported executable/data pair through the native guard before
copying explicitly listed assets from the player's own installation. Only the copy
gets the Aurie loader, mod and essential runtime flags. Multiplayer uses process-local
save directories; system-wide environment variables are not changed.

Native profiles bind to the prepared executable hash. Repatching an executable is
not byte-deterministic, so setup retains the exact verified prepared image locally.
Reinstalling the same package restores that image and preserves the world catalogue
and profile bytes. For an installed copy with the same game and loader versions,
run the new package from a separate folder and choose **Update multiplayer**.
For custom paths, run `Multistonks.exe --update --root "<installed folder>"`
from the new package. An interrupted update can resume from that same package.
Updates preserve the prepared image, existing worlds, settings and local identities.
Changing the underlying game build requires a separate installation.

Removal refuses while a game or world worker from that installation is running.
It deletes only recorded, unchanged game assets. Changed files, unknown files,
private profiles, connection identities, recovery data and the retained image stay.
An ownership manifest cannot designate profile files for removal. Failed setup
records a partial-install manifest when possible, removable through `--uninstall`.
A hard process/power interruption during setup still needs recovery qualification.

Run the preservation/rejection checks against a fresh ignored directory:

```powershell
./tools/distribution/test-installer.ps1 `
  -PackageDirectory tools/native-bridge/build/package-test `
  -TestDirectory tools/native-bridge/build/install-check `
  -GameDirectory 'C:\path\to\your\original\STONKS-9800' `
  -Edition Steam
```

The checks exercise real file copies, loader patching, removal and reinstallation.
They deliberately change disposable package/ownership metadata to check rejection.
They preserve the original executable/data hashes and check profile/settings bytes.
They do not qualify native transactions, existing-character recovery, WAN play or
the entire multiplayer product. Those require native connected gameplay evidence.

The chooser is an interim launcher for the native Host/Join/Load screens. Completing
the requested combined save-menu flow, bounded runtime diagnostics, source-complete
release packaging, clean-PC prerequisites and installed two-PC gameplay remains work.
