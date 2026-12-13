# Windows installer and build instructions

## Windows build 220

Extract `MultiStonks-220.zip` and run `Multistonks.exe`. Select Steam or GOG,
check the STONKS-9800 folder and install. Both editions require 0.11.0.5.
Choose a username for your first profile, then select **Launch**.
The default installation folder is `%LOCALAPPDATA%\MultiStonks-01105`.

On a trusted LAN, choose **Host → All interfaces**. Guests enter the IP and
port in **Join**. Any reachable guest can take a free slot without a code.
The initial TLS connection does not authenticate the host. Returning players
use **Load Game** and a private credential stored with their profile.

## Automatic updates

Choose **Check for updates**. If no public release is available, enter a fine-grained
GitHub token limited to `petervanderhook/multistonks` with read-only **Contents**
permission. The account needs access to this private repo.

Windows protects the token for your account after GitHub accepts it.
Right-click **Check for updates** and choose **Forget GitHub token** to remove it.
With a saved token, the launcher checks private releases on startup,
verifies the installer ZIP against the embedded RSA public key and updates
while the game is closed. A failed check leaves Launch available. If a file
replacement fails, rerun the same build's extracted installer to resume.

## Release hashes

The Steam and GOG editions share one Windows x64 installer. In PowerShell, run
`Get-FileHash .\MultiStonks-220.zip -Algorithm SHA256` before extracting it.
Compare the output to the matching row. The [checksum file](https://github.com/petervanderhook/multistonks/releases/download/friend-test-220/SHA256SUMS.txt) also covers the DLL and mod script.

| Build | File | SHA-256 |
| --- | --- | --- |
| 220 | MultiStonks-220.zip | `7fb13831e7478ae841a473006dd90dce9c7a42a5ee8ca51e9770724f0f73ef5a` |
| 220 | Multistonks.exe | `abaa561a62b43cf532f61feeddae11d23e92125aafeff4b4e50fba33044bf935` |
| 220 | MultiStonks-220-dependencies.zip | `3601bc2600b80dc29d420826643f6b110e243dcade8a6a0a0c512965c0b39bbc` |
| 218 | MultiStonks-friend-test-218-win-x64.zip | `753483afd99d451c0d858c2540211dae1eefab1efb3111acdfb82504413daa19` |
| 218 | Multistonks.exe | `6445ea90d03742a99477eae3b61fe08168570d4155b59f1bd96756ee2ccfe9e2` |

These hashes identify the published files. Local builds can differ because of
compiler versions, build paths, timestamps and generated assembly identifiers.

## Build from source

Use Windows x64 and PowerShell 7. Extract the [build 220 source](https://github.com/petervanderhook/multistonks/archive/refs/tags/friend-test-220.zip)
to a short path and run the commands from the directory containing `tools` and `mods`.
Choose fresh output directories for each build.

### Compile Multistonks.exe only

The launcher uses the .NET Framework 4 x64 C# compiler included with Windows.
The script compiles `Multistonks.cs` and `GitHubUpdates.cs` and embeds the icon.

```powershell
./tools/distribution/build.ps1 -LauncherOnly -OutputDirectory tools/native-bridge/build/launcher
```

The output is `tools/native-bridge/build/launcher/Multistonks.exe`.
Installing the mod also requires the matching manifest and payload built below.

### Build the complete Windows package

Install Visual Studio 2022 Build Tools with the Desktop development with C++
workload, the Windows SDK and CMake. Use Developer PowerShell with `cmake` on PATH.
Save [MultiStonks-220-dependencies.zip](https://github.com/petervanderhook/multistonks/releases/download/friend-test-220/MultiStonks-220-dependencies.zip) in your Downloads folder.
It includes the YYToolkit SDK, Mbed TLS sources and the three pinned loader
binaries with their upstream sources and licenses.

```powershell
$archive = Join-Path $HOME 'Downloads/MultiStonks-220-dependencies.zip'
if ((Get-FileHash $archive -Algorithm SHA256).Hash -ne '3601bc2600b80dc29d420826643f6b110e243dcade8a6a0a0c512965c0b39bbc') {
    throw 'Dependency archive checksum mismatch'
}
$d = 'tools/native-bridge/build/deps'
Expand-Archive $archive $d
Expand-Archive "$d/yytk-d5cc007.zip" "$d/sdk"
cmake -E chdir $d cmake -E tar xjf mbedtls-4.1.2.tar.bz2
cmake -S "$d/mbedtls-4.1.2" -B "$d/mbedtls-build" -G "Visual Studio 17 2022" -A x64 -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF -DGEN_FILES=OFF -DMBEDTLS_FATAL_WARNINGS=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL
cmake --build "$d/mbedtls-build" --config Release --parallel 4
./tools/native-bridge/build.ps1
./tools/distribution/build.ps1 -OutputDirectory tools/native-bridge/build/package-220 -Version friend-test-220 -Release
```

Run `tools/native-bridge/build/package-220/Multistonks.exe` with the rest of the
package beside it. Setup uses your own installed copy of STONKS-9800.
The build checks the x64 loader files from [Aurie v2.0.2](https://github.com/AurieFramework/Aurie/releases/tag/v2.0.2)
and [YYToolkit v5.0.0c](https://github.com/AurieFramework/YYToolkit/releases/tag/v5.0.0c)
against pinned hashes.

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

Close the multiplayer game and any hosted world before uninstalling.
**Uninstall** in the standard installed launcher permanently removes the dedicated
installation folder, including all multiplayer profiles, saves, settings and saved
update access. It also clears the update cache and removes the matching shortcut.
The original Steam or GOG installation and singleplayer saves stay in place.

Custom installations and the maintenance command `--uninstall` retain the conservative
file removal behavior. They preserve profiles and remove only recorded, unchanged game assets.

## Publishing signed updates

Archive the package contents directly as `MultiStonks-220.zip`. Use the current
release number in the filename and the matching `friend-test-220` tag.
Signing is only needed to publish updates through the official launcher.
Sign the final ZIP using `tools/distribution/sign-release.ps1 -Archive <zip>`
with the release key. Attach the ZIP, its detached signature, the dependency
archive and `SHA256SUMS.txt` to the release. Keep local build output out of Git.
