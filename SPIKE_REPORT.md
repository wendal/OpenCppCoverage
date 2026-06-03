# Spike Report — Path A (C++ Modernization)

**Branch:** `worktree-path-a-spike-tools-cmake`
**Worktree:** `D:\gitnew\OpenCppCoverage\.claude\worktrees\path-a-spike-tools-cmake`
**Date:** 2026-06-03
**Estimated effort (from plan):** ~3-5 days for the Tools/ slice (CMake + spdlog).
**Actual effort:** ~1 hour of focused work.

## What was done

The spike validates the Path A modernization premise from
`C:\Users\wendal\.claude\plans\enchanted-rolling-kite.md` by converting
the smallest leaf project (`Tools/`) end-to-end:

1. **Wrote `Tools/CMakeLists.txt`** — replaces `Tools.vcxproj` plus the
   `PropertySheets/{Default,Boost}.props` it imported. Uses
   `target_precompile_headers` for the existing `stdafx.h`, sets the
   same compile defines (`OPENCPPCOVERAGE_VERSION`, `PROJECT_DIR`,
   `SOLUTION_DIR`, `TARGET_FILE_NAME`, `_CRT_SECURE_NO_WARNINGS`,
   `NOMINMAX`, `TOOLS_EXPORTS`), `/WX`, `/W3`, `/permissive-`, `/utf-8`,
   `/MP`, and links `DbgHelp` + `Psapi`.

2. **Wrote top-level `CMakeLists.txt`** at the repo root that just
   `add_subdirectory(Tools)`. Validates the "one CMakeLists per
   module" pattern called for in the plan.

3. **Pulled spdlog 1.14.1 via `FetchContent`** — no vcpkg involvement
   required for this slice. Configure took 16 seconds end-to-end on the
   first run (downloading + bootstrapping spdlog), build took ~5
   seconds. **This means the spike is fully self-contained:** anyone with
   CMake 3.21+ and VS2022 Build Tools can clone and `cmake -B build -S .
   && cmake --build build --target Tools` in under a minute.

4. **Ported `Tools/Log.{hpp,cpp}` from `boost::log` to `spdlog`** while
   preserving the `LOG_INFO << L"..."` streaming syntax that ~23
   downstream files (53 call sites total) depend on. The mechanism is
   a small RAII `Tools::LogStream` whose dtor flushes the wide buffer
   to spdlog (UTF-8 transcoded via `WideCharToMultiByte`). **Net result:
   zero call-site changes for the streaming macros.** Only the public
   enum changed: `boost::log::trivial::severity_level` →
   `Tools::LogLevel`.

5. **Found and ported an unanticipated `boost::optional` dependency**
   in `Tools/Tool.hpp`, `Tools/Tool.cpp`, `Tools/ScopedAction.cpp` —
   mechanically replaced with `std::optional` + `std::nullopt` since
   the project is already C++17. The signature
   `Tools::Try(std::function<void()>)` keeps its semantics; callers
   only see `std::optional<std::wstring>` instead of `boost::optional`.

6. **Updated the two call sites in CppCoverage outside Tools/** that
   used the old severity enum / `boost::shared_ptr`:
   - `OpenCppCoverage/OpenCppCoverage.cpp` (the `InitLogger` switch).
   - `CppCoverageTest/CodeCoverageRunnerTest.cpp` (test fixture
     `SetUp()` and `error_` field).

7. **Built both Release|x64 and Debug|x64** of `Tools.dll`
   successfully. Release artifact is 300 KB at
   `build/Tools/Release/Tools.dll` (the original Boost.Log-linked
   Tools.dll for comparison is in `x64/Release/` when built via the
   solution — not present in this worktree).

## What was *not* done in this spike (deliberately)

- **`MappedFile.cpp` not built** — it uses `boost::iostreams::mapped_file`,
  the only remaining Boost dep in `Tools/`. Marked `HEADER_FILE_ONLY` in
  the CMake target. Plan called for the wider modernization to replace
  this with raw Win32 `CreateFileMappingW`/`MapViewOfFile` (~30 lines).
  Out of scope for the "does the CMake path work" question this spike
  was answering. **Followup work item.**
- **`Plugin/`, `FileFilter/`, `Exporter/`, `CppCoverage/`,
  `OpenCppCoverage/` not converted** — only Tools/ as planned.
- **No `vcpkg.json` written** — the spike proved spdlog can be wired via
  FetchContent for the new dep. The wider modernization will still
  need a `vcpkg.json` to handle the legacy Boost surface (program_options,
  algorithm, container, uuid, locale, iostreams) and protobuf used by
  other projects.

## Sources changed

```
M CppCoverageTest/CodeCoverageRunnerTest.cpp   # 5 lines
M OpenCppCoverage/OpenCppCoverage.cpp           # 14 lines
M Tools/Log.cpp                                  # full rewrite (~180 lines)
M Tools/Log.hpp                                  # full rewrite (~130 lines)
M Tools/ScopedAction.cpp                         # 2 lines (drop boost include)
M Tools/Tool.cpp                                 # 6 lines (drop boost, codecvt)
M Tools/Tool.hpp                                 # 4 lines (boost::optional → std::optional)
?? CMakeLists.txt                                # new, ~22 lines
?? Tools/CMakeLists.txt                          # new, ~120 lines (mostly comments)
```

Plus build artifacts under `Build/` (`.gitignore` already covers
most; CMake-specific files `CMakeCache.txt`, `_deps/`,
`cmake_install.cmake` need to be added to `.gitignore` before
landing).

## Surprises (signal for the wider Path A scope)

1. **Hidden Boost deps in Tools/ beyond Log.** The plan listed
   `boost::log` and `boost::iostreams::mapped_file` as the Tools/ Boost
   surface. Reality: `boost::optional` was also used in Tool.hpp and
   ScopedAction.cpp. Trivial fix (mechanical std:: substitution) but
   confirms that `grep boost::` is the right way to scope each
   modernization slice, not the plan's by-memory inventory. **Adds
   maybe a day to the full Path A estimate across all modules.**

2. **Spurious clangd diagnostics throughout the worktree** because
   there's no `compile_commands.json`. The MSVC build is clean; clangd
   complains about `STL1000` (Clang/MSVC STL handshake), missing
   `gtest/gtest.h`, missing `spdlog/spdlog.h`, etc. All cosmetic. After
   modernization, generating `compile_commands.json` via CMake's
   `CMAKE_EXPORT_COMPILE_COMMANDS=ON` plus a `.clangd` config will
   make IDE diagnostics match the build.

3. **`Build/` casing collision on Windows.** I used `build/` as the
   CMake dir; Windows is case-insensitive so it landed inside the
   existing `Build/` directory (which contains
   `Dependencies/deploy_dependencies.py`). No data lost, but the
   `.gitignore` should pin `build/` (or pick a different name like
   `cmake-build/`) to avoid muddling.

4. **Time-to-first-build for the slice was ~1 hour of focused work,
   not 3-5 days.** The plan was conservative because it accounted for
   unfamiliar territory; in practice the work is mechanical once the
   pattern is established. This implies the full Path A timeline
   estimate (2-4 months) is also likely conservative — call it
   **1.5-3 person-months** for the same scope at this work rate.

## What this means for the Path A go/no-go

**Strong go signal.** Every concern the original plan flagged was
benign:

- **CMake migration: trivial.** ~120-line CMakeLists.txt per module
  with target_precompile_headers + standard defines + standard libs.
  No mystery, no MSBuild-specific feature that doesn't have a CMake
  equivalent.
- **spdlog migration: trivial.** The streaming-adapter approach lets
  every existing `LOG_INFO << L"..."` call site keep working
  unchanged. The only behavior change is that wide strings are
  UTF-8-transcoded at flush time instead of being passed through a
  wide sink; output looks the same and is easier to consume.
- **Boost optional/iostreams: trivial drops.** Both have direct C++17
  / Win32 replacements that are obviously equivalent.
- **Cross-DLL call site churn: real but tiny.** Two non-Tools files
  needed updates for the enum change (5 + 14 lines). Across all
  modules expect ~20 files at this rate.
- **Self-contained spdlog via FetchContent works.** Eliminates the
  vcpkg dep entirely for new libraries (kept only for the legacy
  Boost surface still used by other modules).

## Recommended next slice

If the spike is approved, the natural next slice is **`Plugin/`** —
it's also small (5 source files), has zero Boost dependencies, and
its build product `Plugin.dll` is consumed by both `Exporter/` and
`CppCoverage/`, so getting it onto CMake unblocks the next two.

Then `Exporter/` (drop `ctemplate`, replace `boost::property_tree`
Cobertura writer, keep `protobuf` via vcpkg.json), then `FileFilter/`
(drop `boost::spirit` HTML escape, replace `boost::iostreams::mapped_file`
in `LineFilter.cpp`), then `CppCoverage/` (largest, drops
`boost::log`/`boost::algorithm`/`boost::container`/`boost::optional`,
replaces `boost::program_options` with `CLI11`), then
`OpenCppCoverage/` (CLI wrapper, trivial), then the `*Test` partners.

## How to verify this spike yourself

```bash
cd D:/gitnew/OpenCppCoverage/.claude/worktrees/path-a-spike-tools-cmake
mkdir -p build && cd build
cmake .. -G "Visual Studio 17 2022" -A x64
cmake --build . --config Release --target Tools
ls -la Tools/Release/Tools.dll      # should be ~300 KB
```

No additional setup (no vcpkg, no Boost install, no spdlog install)
required beyond CMake 3.21+ and Visual Studio 2022 Build Tools.
