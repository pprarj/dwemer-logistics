# Building Dwemer Logistics

This repository contains the C++ plugin, pure-rule tests and default configuration.
The game plugin ESL is supplied separately in the release archive. Building this
source does not generate game records or install files into a mod manager.

## Prerequisites

- Windows x64, Visual Studio 2022 with Desktop development with C++, MSVC C++23.
- CMake 3.21 or newer and Git.
- vcpkg, with `VCPKG_ROOT` pointing to your checkout. The manifest pins baseline
  `ee12231b20c95013c6638d845d04c91559a1d1ff`, triplet `x64-windows-static-md`.
- CommonLibSSE-NG submodule at `70c1acd5261210982bd52f6d4468a082fe04d798`
  (alandtse/CommonLibVR v6.7.1). Do not update it with `--remote` to reproduce this release.
- The unmodified SKSE Menu Framework v3 SDK header and license are included.
  See THIRD-PARTY-NOTICES.md for the exact upstream commit and checksums.

```
git clone --recurse-submodules https://github.com/pprarj/dwemer-logistics.git
cd dwemer-logistics
cd plugin-skse
cmake --preset vs2022-windows
cmake --build --preset release
ctest --preset release
```

Alternatively, after configuring, use explicit build directories from the repository root:

```
cmake --build plugin-skse/build --config Release --target DwemerLogisticsTests DwemerLogistics
ctest --test-dir plugin-skse/build -C Release --output-on-failure
```

The preset commands can also be run from `plugin-skse/`, without `-S plugin-skse`.
Use `cmake --build --preset release` and `ctest --preset release` there.
The output is `plugin-skse/build/Release/DwemerLogistics.dll`. Use Release for the
game: Debug requires a debug CRT that players do not normally have. The preset
includes `/Zi` and `/DEBUG:FULL` so the matching PDB can be retained separately.

Visual Studio's developer prompt can override `VCPKG_ROOT`; set it to your vcpkg
checkout after running `VsDevCmd.bat`. A first build restores manifest dependencies
and CommonLib's pinned MinHook v1.3.4 decoder. Offline builds need those dependencies
already available and can supply `FETCHCONTENT_SOURCE_DIR_HDE64` explicitly.
No private directories, scripts or local user presets are required.

## Build outputs and testing

The default `DWEMERLOGISTICS_OUTPUT_FOLDER` is empty. Nothing is copied into a game
or mod folder. An explicit nonempty cache value enables a post-build DLL/TOML copy;
the person choosing that directory is responsible for safe installation.

The 96 pure tests link only DwemerLogisticsEngine, with no game or SKSE runtime.
Their executable exits nonzero on failure. Engine-bound behavior requires a separate
in-game test. A passing build does not prove that the DLL loads in every runtime.
The DLL targets SE/AE; VR is disabled. The handwritten SKSE declaration preserves
Address Library format 5 support. Temporary development probes are not included.

To install a built DLL for a manual test, use a release archive as the mod layout,
replace its DLL with your build, and keep its ESL and TOML. Runtime dependencies are
SKSE64, Address Library and SKSE Menu Framework matching the game setup. Do not
redistribute game assets or dependencies taken from a local installation.

## Licensing

First-party source: GPL-3.0-only, copyright (c) 2026 Awrawra. See LICENSE.
Preserve third-party licenses and notices when redistributing a build or source.
