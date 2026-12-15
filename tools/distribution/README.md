# Build from source

[Source for Proton 227.1](https://github.com/petervanderhook/multistonks/archive/refs/tags/proton-227.1.zip) · [Dependencies](https://github.com/petervanderhook/multistonks/releases/download/proton-227.1/MultiStonks-227-dependencies.zip)

Run the commands from the repository root in PowerShell 7 on Windows x64. Use a fresh output directory for each build.

## Launcher only

Requires the .NET Framework 4 C# compiler included with Windows.

```powershell
./tools/distribution/build.ps1 -LauncherOnly -OutputDirectory tools/native-bridge/build/launcher
```

## Full installer

Requires Visual Studio 2022 Build Tools with **Desktop development with C++**, the Windows SDK and CMake. Place the dependencies ZIP in the repository root.

```powershell
$deps = 'tools/native-bridge/build/deps'
Expand-Archive ./MultiStonks-227-dependencies.zip $deps
Expand-Archive "$deps/yytk-d5cc007.zip" "$deps/sdk"
cmake -E chdir $deps cmake -E tar xjf mbedtls-4.1.2.tar.bz2
cmake -S "$deps/mbedtls-4.1.2" -B "$deps/mbedtls-build" -G "Visual Studio 17 2022" -A x64 `
  -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF -DGEN_FILES=OFF `
  -DMBEDTLS_FATAL_WARNINGS=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL
cmake --build "$deps/mbedtls-build" --config Release --parallel 4
./tools/native-bridge/build.ps1
./tools/distribution/build.ps1 -OutputDirectory tools/native-bridge/build/package-227 -Version proton-227.1 -Release
```

ZIP the contents of `package-227` with the executable at the archive root.

## Release hashes

[SHA-256 checksums for Proton 227.1](../../README.md#proton-2271-checksums)
