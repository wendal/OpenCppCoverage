# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Modernization in progress

This codebase is mid-modernization. The authoritative references are:

- **`MODERNIZATION_PLAN.md`** — the "what" and "why". Architectural
  decisions, scope, compatibility guarantees, risk register.
- **`DEV_SCHEDULE.md`** — the "when" and "how". Slice-by-slice
  schedule with acceptance criteria.
- **`SPIKE_REPORT.md`** — the validation slice that landed on the
  `modernize-cmake` branch (commit `b9f0667`).

**Direction:** C++ modernization (Path A) on the `modernize-cmake`
branch. **Not** a Rust rewrite — that option was evaluated and
rejected (see `C:\Users\wendal\.claude\plans\enchanted-rolling-kite.md`
for the record).

The legacy MSBuild solution and the new CMake build co-exist during
the migration. Both are valid; new work happens in CMake.

## What this is

OpenCppCoverage is a Windows-only, non-intrusive line coverage tool for native C++. It attaches to a target process with the Win32 debugger API, walks its PDB via the DIA SDK to enumerate source lines, sets INT3 breakpoints on each line's first instruction, and records which fire. There is no instrumentation step — the user's binary is run unmodified.

## Build

Two valid paths during the modernization; pick by branch.

### Legacy MSBuild (master and pre-Slice-0 modules)

```bash
# 1. Install third-party libs (one-time). Two paths:
#    Fast (what CI does) — downloads a pre-built nupkg into ./packages/:
powershell -File InstallThirdPartyLibraries.ps1
#    From source — pins vcpkg to a specific commit, builds Boost/Poco/protobuf/
#    gtest/ctemplate for x86+x64, exports as ThirdParty.1.4.0.nupkg, installs it.
#    Takes hours; only needed when bumping deps:
BuildThirdPartyDependencies.bat

# 2. Build (CI builds Debug|x64; do the same locally unless you need x86/Release):
msbuild /m CppCoverage.sln /p:Configuration=Debug /p:Platform=x64
```

Output lands in `x64/Debug/` (or `Debug/` for Win32). `CreateRelease.bat` packages a release tree under `NewRelease/` — its DLL list is stale (refers to `boost_*-vc120-mt-1_55.dll`); update names before using.

### New CMake (post-Slice-0 modules on `modernize-cmake` branch)

```bash
# Self-contained; spdlog 1.14.1 is fetched at configure time.
# No vcpkg setup, no NuGet restore, no third-party install needed.
cmake -B build -S . -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target Tools
```

Only `Tools/` is on CMake as of the spike. The other modules land
slice by slice per `DEV_SCHEDULE.md`. After a slice lands, the new
target appears in `--target`; the legacy `.sln` keeps building the
non-migrated modules until Slice 8 cleans them up.

### Common config regardless of build system

- **Platform toolset:** v142 (VS2019); the CMake build also targets
  VS2022 via the generator.
- **Language standard:** C++17.
- **`/WX` (warnings-as-errors):** enforced. New warnings break the
  build.
- **Version string:** `OPENCPPCOVERAGE_VERSION`, set in
  `PropertySheets/Default.props` for the legacy build and in the
  per-module `CMakeLists.txt` for the CMake build. Bump in both
  places when the legacy solution is removed (Slice 8).
- **MSBuild-injected defines** `PROJECT_DIR`, `SOLUTION_DIR`,
  `TARGET_FILE_NAME`, `OUT_DIR`: tests use these to locate fixture
  data; running test exes from a different cwd is fine but moving
  them out of their build dir breaks the lookups. The CMake build
  replicates these in the per-module `CMakeLists.txt` via
  `target_compile_definitions(... "PROJECT_DIR=R\"|(...)\|"")`.

## Test

Tests use GoogleTest. Each subsystem has a parallel `*Test` project. Run the built exe directly:

```bash
# Legacy build
.\x64\Debug\CppCoverageTest.exe
# CMake build
.\build\Tools\Debug\CppCoverageTest.exe     # (after Slice 4)

# Single test or pattern (standard gtest filter)
.\x64\Debug\CppCoverageTest.exe --gtest_filter=BreakPointTest.*
.\x64\Debug\CppCoverageTest.exe --gtest_filter=ExecutedAddressManagerTest.OneAddress
```

CI runs each test exe separately and skips two by default — replicate locally:

- `CppCoverageTest`: skip `CodeCoverageRunnerTest.OptimizedBuild` (needs VS2013 installed)
- `FileFilterTest`: skip `RelocationsExtractorTest.Extract` (needs `mspdbcore.dll` on PATH)

Several non-`*Test` projects (`TestCoverageConsole`, `TestCoverageSharedLib`, `TestCoverageOptimizedBuild`, `TestCppCli`) are **target binaries**, not test runners — `CppCoverageTest` launches them under coverage and asserts on the resulting `CoverageData`. When fixing a coverage bug, the failing test usually points you to one of these targets to study. `TestHelper` is a shared library of test utilities (e.g. `CoverageDataComparer`, `TemporaryPath`).

## Module layout — what depends on what

The solution is **one EXE + five DLLs + their test partners**. Dependencies flow strictly downward:

```
OpenCppCoverage (exe, CLI entry)         <- main.cpp -> OpenCppCoverage::Run
        |
        v
CppCoverage (core: debugger, breakpoints, options, filter mgr)
        |
        +--> FileFilter (path/wildcard matching, unified-diff parser,
        |                optimized-build line filter, PE relocations)
        +--> Exporter   (HTML via CTemplate, Cobertura XML, Binary via protobuf,
        |                + plugin loader for 3rd-party exporters)
        +--> Plugin     (data types: CoverageData / Module / File / Line + IExportPlugin)
        +--> Tools      (Log, MiniDump, PEFileHeader, MappedFile, ScopedAction)
```

`Plugin` and `Tools` are the leaf libraries — everything else can include from them. `CppCoverage` is the orchestrator; the EXE in `OpenCppCoverage/` is intentionally thin (`OpenCppCoverage.cpp` ~250 lines) and exists mostly to parse options, instantiate `cov::CodeCoverageRunner`, then hand the resulting `Plugin::CoverageData` to selected exporters. When changing coverage semantics, the change almost always lives in `CppCoverage/`; when changing report output, in `Exporter/`.

**Modernization slice order (per `DEV_SCHEDULE.md`):** Tools ✅ → Plugin → Exporter → FileFilter → CppCoverage → OpenCppCoverage → *Test partners → CI → legacy cleanup. Each slice lands as a self-contained commit (or small chain).

### Core flow (read these files together to understand a coverage run)

1. `OpenCppCoverage/OpenCppCoverage.cpp` — `Run()` constructs `OptionsParser` (with any registered `IOptionParser` extras like `ExportOptionParser`), parses argv into `cov::Options`, then calls the file-scope `Run()` which builds `RunCoverageSettings` and invokes `CodeCoverageRunner::RunCoverage`.
2. `CppCoverage/CodeCoverageRunner.cpp` — implements `IDebugEventsHandler`. `RunCoverage` instantiates a `Debugger` and dispatches `OnCreateProcess` / `OnLoadDll` / `OnException` callbacks.
3. `CppCoverage/Debugger.cpp` — owns the `WaitForDebugEvent` loop. Tracks per-process/thread handles, decides what to do on each Windows debug event, optionally follows child processes.
4. On each module load, `MonitoredLineRegister` uses `DebugInformationEnumerator` (DIA SDK wrapper in `CppCoverage/Dia/`) to enumerate source lines, filters them through `CoverageFilterManager` (modules × sources × unified-diff × optimized-build × line-regex), and asks `BreakPoint` to write INT3 at each kept address. Addresses are recorded in `ExecutedAddressManager`.
5. When a breakpoint fires, `OnException` restores the original byte, marks the address executed, and single-steps past it.
6. After the target exits, `CodeCoverageRunner` assembles a `Plugin::CoverageData` from `ExecutedAddressManager`; `CoverageDataMerger` folds in any `--input_coverage` files; exporters write reports.

### Exporter dispatch

`OpenCppCoverage::Export` (in `OpenCppCoverage.cpp`) builds a fixed map of built-in `IExporter` implementations (`HtmlExporter`, `CoberturaExporter`, `BinaryExporter`) keyed by `OptionsExportType`. Any `--export_type` whose type is `Plugin` is forwarded to `ExporterPluginManager`, which loads DLLs from `<exe-dir>/Plugins/Exporter/` via `PluginLoader<Plugin::IExportPlugin>`. HTML output requires the `Template/` folder to sit next to the exe — see `GetTemplateFolder()`.

### Binary export format

`Exporter/Binary/CoverageData.proto` is the protobuf schema; the generated `CoverageData.pb.{h,cc}` are .gitignored and produced at build time. If protoc output goes stale, rebuild the `Exporter` project (it runs protoc as a pre-build step). **The wire format is preserved exactly during the modernization** so old `.cov` files keep being readable via `--input_coverage`.

## Conventions to match

- `*Export.hpp` / `*_DLL` macros (`CPPCOVERAGE_DLL`, `EXPORTER_DLL`, etc.) gate `__declspec(dllexport)` vs `__declspec(dllimport)`. Public types crossing DLL boundaries must use the module's macro; missing it produces unresolved-external link errors.
- Every project has `stdafx.h` / `stdafx.cpp` (some are renamed to `pch.h`) as a precompiled header. New translation units must `#include "stdafx.h"` first. In the CMake build, this is set up via `target_precompile_headers(... PRIVATE stdafx.h)` with `SKIP_PRECOMPILE_HEADERS` on the PCH creator and `dllmain.cpp`.
- **During the migration**, each project's `packages.config` (legacy) and the per-module `CMakeLists.txt` (new) declare the third-party deps separately. New code lands against the CMake target; legacy vcxproj refs are kept for parallel builds.
- **Logging is now spdlog, not boost::log** (post-Slice-0). The `LOG_INFO << L"..."` streaming syntax is preserved via a `Tools::LogStream` RAII adapter; severity goes through `Tools::LogLevel` (not `boost::log::trivial::severity_level`). New code should not include any `<boost/log/...>` header.
- **Wide strings** (`std::wstring`, `LOG_INFO << L"..."`) are the norm — paths come from Win32 APIs as wide.
- **Optional values** are `std::optional`, not `boost::optional` (post-Slice-0). New code should `#include <optional>` and use `std::nullopt`.
- **Memory-mapped files** use raw Win32 `CreateFileMappingW` / `MapViewOfFile` in new code; `boost::iostreams::mapped_file` is being phased out in Slice 3 / 3.5.
