# Modernization Plan

**Status:** Approved 2026-06-03
**Branch:** `modernize-cmake`
**Owner:** Wendal Chen

## Background

OpenCppCoverage is a 20.5k-LOC, Windows-only C++ tool that depends on the
Win32 debugger API, the DIA SDK, and PE-format PDBs. The C++ code is solid;
the pain is in the dependency and build layers. The most-cited contributor
complaints are:

- **Baroke build setup.** MSBuild + 17 `.vcxproj` files + 9 property sheets
  in `PropertySheets/` + a vcpkg-built NuGet package (`ThirdParty.1.4.0`)
  that must be restored to `./packages/`. New contributors give up before
  they compile anything.
- **Dead Boost sub-libraries** (`boost::regex`, `boost::filesystem`,
  `boost::spirit`, `boost::range`) still installed via vcpkg.
- **Barely-used Boost sub-libraries** that survive in the source
  (`boost::log`, `boost::iostreams::mapped_file`, `boost::container::small_vector`,
  `boost::uuid`, `boost::locale`, `boost::optional`) — each one adds build
  cost and a layer of complexity.
- **`ctemplate`** is unmaintained (last meaningful activity ~2018).
- **ATL/COM ceremony** for the single DIA consumer.

## Goals

1. **Easier to build.** `git clone && cmake -B build -S . && cmake --build
   build` produces a working `OpenCppCoverage.exe` on any machine with
   CMake 3.21+ and VS2022 Build Tools. No vcpkg bootstrap, no NuGet
   restore, no platform-specific install steps.
2. **Easier to understand.** Drop the dead Boost surface. Replace
   ctemplate with a modern, maintained templating library. Modernize
   logging. End-of-state C++17 (already standard) idioms throughout.
3. **Behavior-preserving.** Every existing CLI flag keeps the same name
   and semantics. The binary `.cov` file format is preserved exactly
   (so `--input_coverage` can read old artifacts). The 208-test GoogleTest
   suite is the contract.
4. **Incremental and safe.** The legacy vcxproj solution keeps building
   in parallel with the new CMake build. Each module is migrated one at
   a time, each slice lands as its own commit, and a slice is "done"
   only when the full test suite passes against the migrated module.

## Non-goals (explicitly out of scope)

- **No Rust rewrite.** Path C (full Rust rewrite, 12-18 person-months,
  medium-high risk) was evaluated and rejected in favor of this Path A
  modernization. The decision is recorded in
  `C:\Users\wendal\.claude\plans\enchanted-rolling-kite.md`. The Rust
  option is not closed off forever, but the right time to revisit it
  is after this modernization has shipped, not instead of it.
- **No Linux/macOS support.** The tool is debugger-API-bound to Windows;
  the host rebuild is on Windows only.
- **No changes to the Visual Studio extension** (`OpenCppCoveragePlugin`).
  That is a separate repo with its own lifecycle.
- **No changes to the `.proto` schema** (`Exporter/Binary/CoverageData.proto`).
  The on-disk `.cov` format must stay bit-identical for backward
  compat with `--input_coverage`. We may add *new* proto fields in
  future versions, but not change existing ones.
- **No changes to the public C++ ABI of the DLLs.** `OpenCppCoverage.exe`
  is the only first-party consumer; the DLLs are not a public API. (If
  external consumers exist, they are exposed via the plugin ABI, which
  is preserved as-is.)

## Architectural Decisions

| Area | Decision | Rejected alternative | Why |
|---|---|---|---|
| Build system | **CMake 3.21+** with `Visual Studio 17 2022` generator (multi-config). | Stay on MSBuild/`.vcxproj`. | Direct contributor pain point. vcxproj adds a hard VS-install dependency; CMake works with Build Tools too. |
| Dependency manifest | **`vcpkg.json` at repo root** for the legacy Boost subset + protobuf; **`FetchContent` for new deps** (spdlog, CLI11, inja, pugixml). | Stay on the custom NuGet `ThirdParty.1.4.0` flow. | New contributors cannot bootstrap the NuGet flow without vcpkg first; vcpkg.json in manifest mode auto-resolves. |
| Logging | **spdlog 1.14+**. | Keep `boost::log`. | Boost.Log is well below its capability ceiling; spdlog builds in 2-3 seconds vs. Boost.Log's 30+ seconds. The streaming syntax `LOG_INFO << L"foo"` is preserved via a small RAII adapter in `Tools/LogStream`. |
| CLI parser | **CLI11 2.4+**. | Keep `boost::program_options`. | CLI11 supports config files and composing options natively, is header-only, and ships with a `FromStr` adapter that fits the `?` and `:` separators we use. |
| HTML templating | **inja 10+** (or **minijinja** if the minifier matters). | Keep `ctemplate`. | ctemplate is unmaintained. inja is a header-only Jinja2 implementation that covers our two templates + one section + three booleans trivially. |
| Cobertura XML writer | **pugixml 1.13+**. | Keep `boost::property_tree`. | property_tree's XML writer is undocumented and a known pain point. pugixml is the de-facto standard. Also fixes the `<sources>` drive-root bug while we're at it. |
| COM/DIA smart pointer | **`wil::com_ptr_t`** (Microsoft WIL). | Keep `ATL::CComPtr`. | Removes the ATL dep. WIL is shipped by Microsoft as a NuGet (`Microsoft.Windows.ImplementationLibrary`) that FetchContent or vcpkg can pull. |
| Memory-mapped file | Raw Win32 `CreateFileMappingW` + `MapViewOfFile`. | Keep `boost::iostreams::mapped_file`. | Single call site in `Tools/MappedFile.cpp`; ~30 lines. Removes a Boost dep. |
| PCH | CMake `target_precompile_headers`. | Drop PCHs. | Keeps build time comparable. The existing `stdafx.h` (just `<windows.h>`) is unchanged. |
| Test framework | **Keep gtest 1.x** for the existing test suite. | Move to Catch2. | Porting 208 tests is a separate project; gtest works fine. |
| Test execution | **CTest** for running test executables. | Standalone `.bat` in CI. | CTest is built into CMake; trivial integration. |

## Compatibility Guarantees

These are user-visible and the modernization **must not break them**:

1. **All 19 user-facing CLI flags** (defined in
   `CppCoverage/ProgramOptions.cpp:35-104`) keep their names, types, and
   semantics. Hidden options (`--plugin`, positional `programToRun` and
   its trailing args) likewise.
2. **Config-file format** (`--config_file`) accepts the same INI-style
   syntax and the same flag names. The 4 `OptionsParserConfigTest`
   cases are the contract.
3. **Binary `.cov` file format** is bit-identical. The on-disk layout
   is a 4-byte `FileTypeId` varint followed by varint-length-prefixed
   `ModuleCoverage` protobuf messages, defined in
   `Exporter/Binary/CoverageDataSerializer.cpp:96-124` and
   `CoverageDataDeserializer.cpp:41-119`. Test:
   `ExporterTest/CoverageDataSerializerTest.cpp`.
4. **The 208 GoogleTest cases** are the contract. A slice is done
   only when the full suite passes against the migrated module. The
   two CI skips (`CodeCoverageRunnerTest.OptimizedBuild` needs VS2013,
   `RelocationsExtractorTest.Extract` needs `mspdbcore.dll`) are
   preserved.
5. **Plugin ABI** (`extern "C" Plugin::IExportPlugin* CreatePlugin()`)
   is preserved exactly. The C++ vtable and the
   `Plugin.dll`-shared types (`CoverageData`, `ModuleCoverage`, etc.)
   stay C++.

## Slice Sequence

See `DEV_SCHEDULE.md` for the per-slice detail. High-level order is
driven by dependency:

```
Tools (DONE) ─┐
              ├─→ Plugin ─┐
              ├─→ Exporter ─┐
              └─→ FileFilter ─┐
                              ├─→ CppCoverage ─→ OpenCppCoverage
                              │                         │
                              └─→ *Test partners ←──────┘
                                                        │
                                                        └─→ CI / release
```

`Tools` is done (commit `b9f0667`). `Plugin` is unblocked because it
has zero Boost deps. `Exporter` and `FileFilter` both depend on
`Plugin`. `CppCoverage` depends on `Tools`, `FileFilter`, and the
debugger API directly. `OpenCppCoverage` is the CLI wrapper that ties
everything together and is the last code-bearing project. Tests can
start migrating as soon as the production code they exercise is
migrated.

## Risk Register

| Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|
| Hidden Boost dep not in the plan's inventory, breaks the build mid-slice. | High (already happened once — `boost::optional` in `Tool.hpp`). | Low — mechanical fix. | After each slice, run `git grep "boost/"` on the migrated sources. Treat any hit as a P0 fix for that slice. |
| `boost::program_options` semantic mismatch with CLI11 (config-file precedence, composing behavior). | Medium. | High — would break user CI. | Test against the 20 `OptionsParser*Test.cpp` cases before declaring the slice done. Manual smoke test of `--config_file` and `--unified_diff` cases. |
| Binary `.cov` wire format drift if `prost`/`protobuf-codegen` is used. | Medium. | High — would break `--input_coverage` interop. | Test: `ExporterTest/CoverageDataSerializerTest.cpp` is the contract. Add a round-trip test: produce a `.cov` with the legacy code, read it with the new code, assert equality. (Reverse direction for round-trip coverage.) |
| Clangd / IDE noise from missing `compile_commands.json`. | Certain. | Low — cosmetic. | Set `CMAKE_EXPORT_COMPILE_COMMANDS=ON` in the root `CMakeLists.txt` once we have more than one target; add a `.clangd` config. |
| `Build/` (vs `build/`) Windows case-insensitive collision reappears. | High — happened during the spike. | Low — easy to clean. | `.gitignore` now pins `Build/ALL_BUILD.vcxproj` etc.; the modernization adds a non-colliding dir like `cmake-build/`. |
| DIA SDK MSBuild property sheet (`PropertySheets/Dia.props` + `DiaGuids-*.props`) is hard to translate to CMake. | Medium. | Medium — `CppCoverage/DebugInformationEnumerator.cpp` is the single DIA consumer. | Adopt `find_package(diaguids)` if/when it appears; until then, replicate the include and link paths with `target_include_directories` and `target_link_libraries`. The DIA SDK ships with Visual Studio; the include path is `$(VsInstallRoot)\DIA SDK\include` and the libs are `diaguids.lib` (x86/x64 in `DIA SDK\lib\{amd64,\}`). |
| Custom `LastCoverageResults.log` file format with non-ASCII content. | Low. | Low. | The UTF-8 transcoding is verified by the `SpecialChars` test family. If it breaks, fall back to `MultiByteToWideChar(CP_UTF8, ...)` in the formatter (a 3-line change). |
| WIL (`Microsoft.Windows.ImplementationLibrary`) build time on a clean clone. | Low. | Low. | ~2 seconds, FetchContent-cached. |

## Validation Strategy

After every slice:

1. **Build.** Both `Debug|x64` and `Release|x64` of the migrated
   targets succeed via CMake.
2. **Legacy build still works.** The `.sln` solution still builds the
   non-migrated modules. (Validates that we haven't introduced a
   cross-module header break by accident.)
3. **Targeted tests.** Run the test executable(s) covering the migrated
   module. Must pass.
4. **Manual smoke test.** For slices that touch the CLI
   (`CppCoverage`, `OpenCppCoverage`), run the actual exe against
   `TestCoverageConsole/TestBasic.cpp` and confirm the coverage report
   looks the same as the legacy build.

After all slices:

5. **End-to-end CI equivalence.** The full `CppCoverageTest`,
   `ExporterTest`, `FileFilterTest`, `OpenCppCoverageTest`, `PluginTest`,
   `ToolsTest` suites pass on the CMake build. The two CI skips are
   preserved.
6. **`.cov` interop round-trip.** Produce a `.cov` with the legacy
   build, read it with the new build (and vice versa) — assert
   equality. Documents in `ExporterTest/CoverageDataSerializerTest.cpp`
   are the test scaffolding.
7. **Fresh-clone clean-build test.** On a contributor machine without
   vcpkg, NuGet, or Visual Studio extensions: `git clone && cmake -B
   build -S . && cmake --build build` should produce a working
   `OpenCppCoverage.exe` in under 5 minutes.

## Rollback Plan

- **Per-slice:** the migration is committed in atomic commits; reverting
  one slice is `git revert <sha>`. The legacy `.sln` solution and
  per-project `.vcxproj` files remain in the tree for the duration of
  the modernization, so a slice can be reverted without breaking the
  build.
- **Whole-project:** if a fundamental issue surfaces (e.g., CLI11 turns
  out to be incompatible with the config-file syntax), the branch is
  abandoned; the master branch is unchanged. The user keeps the
  existing tool and the spike branch.
- **CI:** during the migration, the CI workflow continues to build
  the legacy solution. The new CMake build is added as a parallel
  check that does not gate PRs until the final slice is done.

## Status Tracking

Each slice is a commit (or a small chain of commits). The branch
`modernize-cmake` is the source of truth. When all slices land,
`modernize-cmake` is merged into `master` and the legacy solution is
removed in a follow-up cleanup commit.

See `DEV_SCHEDULE.md` for the slice-by-slice schedule, including
acceptance criteria per slice.

## References

- `C:\Users\wendal\.claude\plans\enchanted-rolling-kite.md` — the
  feasibility evaluation that chose this path over the Rust rewrite.
- `SPIKE_REPORT.md` — the Tools/ slice that validated the approach.
- `.github/workflows/continuous-integration-workflow.yml` — the CI
  workflow that defines the canonical build & test command.
