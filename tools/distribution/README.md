# Build from source

[Source for build 228](https://github.com/petervanderhook/multistonks/archive/refs/tags/friend-test-228.zip) · [Dependencies](https://github.com/petervanderhook/multistonks/releases/download/friend-test-228/MultiStonks-228-dependencies.zip)

Run the commands from the repository root in PowerShell 7 on Windows x64. Use a fresh output directory for each build.

## Launcher only

Requires the .NET Framework 4 C# compiler included with Windows.

```powershell
./tools/distribution/build.ps1 -LauncherOnly -OutputDirectory tools/native-bridge/build/launcher
```

To export a profile before updating, build the standalone Windows tool.

```powershell
./tools/distribution/build.ps1 -SaveExporterOnly -OutputDirectory tools/native-bridge/build/save-export
```

## Full installer

Requires Visual Studio 2022 Build Tools with **Desktop development with C++**, the Windows SDK and CMake. Place the dependencies ZIP in the repository root.

```powershell
$deps = 'tools/native-bridge/build/deps'
Expand-Archive ./MultiStonks-228-dependencies.zip $deps
Expand-Archive "$deps/yytk-d5cc007.zip" "$deps/sdk"
cmake -E chdir $deps cmake -E tar xjf mbedtls-4.1.2.tar.bz2
cmake -S "$deps/mbedtls-4.1.2" -B "$deps/mbedtls-build" -G "Visual Studio 17 2022" -A x64 `
  -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF -DGEN_FILES=OFF `
  -DMBEDTLS_FATAL_WARNINGS=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL
cmake --build "$deps/mbedtls-build" --config Release --parallel 4
./tools/native-bridge/build.ps1
./tools/distribution/build.ps1 -OutputDirectory tools/native-bridge/build/package-228 -Version friend-test-228 -Release
```

Run `tools/native-bridge/build/package-228/Multistonks.exe` or ZIP the contents of `package-228` with the executable at the archive root.

## Release hashes

[SHA-256 checksums for build 228](../../README.md#build-228-checksums)
