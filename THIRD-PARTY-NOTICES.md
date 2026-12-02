# Third-party notices

Dwemer Logistics first-party source is copyright (c) 2026 Awrawra and licensed
under GPL-3.0-only (see LICENSE). Third-party grants remain their own.

## CommonLibSSE-NG

Repository: https://github.com/alandtse/CommonLibVR
Submodule commit: 70c1acd5261210982bd52f6d4468a082fe04d798 (v6.7.1, ng lineage).
The submodule retains its own copyright notices and GPL version 3 COPYING.
The DLL links this library. The full license is also in licenses/CommonLibSSE-NG.txt.

## SKSE Menu Framework v3 SDK

Repository: https://github.com/QTR-Modding/SKSE-Menu-Framework-3
Commit: f93a7290f08f7f2666ee3c604afa2dc25dcd03b1
Original file: resources/SKSEMenuFramework.h
Local file: plugin-skse/extern/SKSEMenuFramework/SKSEMenuFramework.h (unmodified).
SHA256: 4dca8c4ec8be278b87858bd7ce9094a36696dd89f44c1b860b2b9e1fcfb1cd78
License: GNU LGPL version 2.1; original LICENSE at the same commit, retained beside
the header and in licenses/SKSE-Menu-Framework.txt.
License SHA256: 20c17d8b8c48a600800dfd14f95d5cb9ff47066a9641ddeab48dc54aec96e331
The SDK resolves the separately installed framework DLL dynamically. It is not
relicensed by the first-party SPDX notices. No framework DLL is redistributed.

## Build dependencies

The vcpkg manifest pins its baseline and direct packages. Original license and
copyright texts for those packages and linked transitive Zydis/Zycore are retained
in licenses/: directxmath, directxtk, fmt, nlohmann-json, rapidcsv, safetyhook,
simpleini, spdlog, toml11, xbyak, zycore and zydis. The source archive contains no
dependency binaries. The release notice file includes these texts as well.

CommonLib's patch-safety decoder uses MinHook v1.3.4 (BSD 2-clause). Its original
license is retained in licenses/minhook.txt; CommonLib fetches that pinned source.

Game records, textures, meshes, scripts and other Bethesda data are not included
in this source repository. The release ESL references game forms; obtain the ESL
from a published release rather than copying game data into this repository.
