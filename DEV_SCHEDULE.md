# Development Schedule

**Companion to:** `MODERNIZATION_PLAN.md`
**Total estimate:** ~1.5-3 person-months (one engineer). Slices can be
parallelized with multiple engineers; the sequence below assumes a
single contributor.

## Slicing strategy

Each slice is a self-contained unit of work that:
- touches one project (one folder under the repo root)
- has clear acceptance criteria
- lands as 1-3 commits
- is "done" when the acceptance criteria pass

Slices are ordered by **dependency**: a slice that other slices depend
on goes first. Within a slice, the order is: build system first
(zero behavior change), then library swaps (one dep at a time), then
behavior preservation tests.

A "release gate" is a checkpoint that must be passed before starting
the next slice — typically a `git grep` plus a `cmake --build` plus
the test suite.

---

## Slice 0 — Tools/ (DONE ✅)

**Commit:** `b9f0667` (on branch `modernize-cmake`)
**Report:** `SPIKE_REPORT.md`

Replaced `Tools/Tools.vcxproj` + `PropertySheets/{Default,Boost}.props`
with a self-contained `Tools/CMakeLists.txt`. spdlog 1.14.1 via
`FetchContent`. `boost::log` and `boost::optional` removed (mechanical
substitution to spdlog / `std::optional`).

Two cross-DLL call sites updated for the new `Tools::LogLevel` enum.

**Acceptance (all met):**
- [x] `Tools.dll` builds in both `Debug|x64` and `Release|x64` via
      `cmake --build`.
- [x] Zero Boost dependencies remain in `Tools/` (excluding
      `MappedFile.cpp`, which is excluded from the spike target with
      `set_source_files_properties(... HEADER_FILE_ONLY TRUE)` and
      scheduled for Slice 3.5).
- [x] The 23 files that use `LOG_*` macros keep working byte-identically
      (no call-site changes for the macros).
- [x] `git grep boost/ Tools/` returns no hits on production code paths
      of the migrated sources.

---

## Slice 1 — Plugin/ (1-2 days)

**Why first:** zero Boost dependencies, five source files, pure data
types. It is consumed by both `Exporter/` and `CppCoverage/`, so
getting it on CMake unblocks both. It also establishes the
CMakeLists.txt pattern for modules that other modules link against.

**Files to create:**
- `Plugin/CMakeLists.txt`

**Files to add to root `CMakeLists.txt`:**
- `add_subdirectory(Plugin)`

**Acceptance criteria:**
- [ ] `Plugin.dll` builds in both configs via CMake.
- [ ] All public interfaces (`CoverageData`, `ModuleCoverage`,
      `FileCoverage`, `LineCoverage`, `IExportPlugin`) keep their
      `__declspec(dllexport)` / `__declspec(dllimport)` semantics
      (i.e., the `PLUGIN_DLL` macro continues to work as before).
- [ ] `PluginTest.exe` builds via CMake (add the test to the same
      `CMakeLists.txt`) and all 5 `PluginTest` cases pass.
- [ ] No behavioral change: Plugin.dll has no Boost deps today and
      still has none.

**Release gate:** PluginTest passes; downstream consumers (`Exporter/`,
`CppCoverage/`) can `#include "Plugin/Exporter/..."` headers against
both the legacy `.sln` and the new CMake build.

---

## Slice 2 — Exporter/ (1-2 weeks)

**Why second:** depends on `Plugin/`. Largest "new dep" churn of any
slice: drops ctemplate, drops `boost::property_tree`, and adds three
new deps (inja, pugixml). The HTML template changes are user-visible
but minimal (Jinja2 syntax is close to ctemplate's).

**Files to create:**
- `Exporter/CMakeLists.txt`

**Files to touch:**
- `Exporter/Exporter.vcxproj` (do not delete yet — keep building via
  the legacy `.sln` until this slice is done; remove in Slice 9).
- `Exporter/CoberturaExporter.{hpp,cpp}` — switch from
  `boost::property_tree` to `pugixml`. Fix the `<sources>` drive-root
  bug while we're here (use `path.root_directory()` only when not
  empty; emit a `<source>${path}</source>` per unique root).
- `Exporter/Html/TemplateHtmlExporter.{hpp,cpp}` — switch from
  ctemplate to inja. Translate `{{TITLE}}`, `{{#ITEMS}}`, etc. to
  inja syntax (`{{ title }}`, `{% for item in items %}`, etc.).
- `Exporter/Html/HtmlFileCoverageExporter.cpp:126` — drop the
  `boost::spirit::classic::xml::encode` call; replace with a 5-line
  manual `str::replace` chain (`&` → `&amp;`, `<` → `&lt;`, `>` →
  `&gt;`).
- `Exporter/Html/Template/{Main,Source}Template.html` — translate to
  inja syntax. Keep the same data fields, sub-sections, and visual
  layout.
- `Exporter/Binary/CoverageData.{pb.hpp,pb.cc}` — these are
  *generated*; do not edit. Verify that CMake's protoc step produces
  the same bytes (it should, given the unchanged `.proto`).

**Files to add to root `vcpkg.json`** (new file):
```json
{
  "name": "opencppcoverage",
  "version-string": "0.9.9.0",
  "dependencies": [
    "boost-iostreams",
    "boost-optional",
    "boost-algorithm",
    "boost-container",
    "boost-program-options",
    "boost-property-tree",
    "boost-uuid",
    "boost-locale",
    "boost-range",
    "boost-log",
    "boost-filesystem",
    "boost-regex",
    "boost-spirit",
    "boost-uuid",
    "boost-iostreams",
    "boost-thread",
    "boost-date-time",
    "boost-chrono",
    "boost-system",
    "poco",
    "protobuf",
    "gtest",
    "ctemplate"
  ]
}
```

(Many of these are still needed by other modules; this lists the
*full* set needed at modernization completion. As subsequent slices
drop deps, edit the list.)

**New deps:**
- `inja` via FetchContent
- `pugixml` via FetchContent (or vcpkg)

**Acceptance criteria:**
- [ ] `Exporter.dll` builds in both configs via CMake.
- [ ] All `ExporterTest` cases (~30) pass on the CMake build.
- [ ] Golden-file tests pass: `CoberturaExporterTest` (compare against
      `ExporterTest/Data/CoberturaExporterExpectedResult.xml` with the
      `timestamp` regex-replace) and `TemplateHtmlExporterTest`.
- [ ] HTML output renders identically in browser (manual smoke test).
- [ ] Binary `.cov` writer produces the same bytes as the legacy code
      (`CoverageDataSerializerTest::Serialize` and the round-trip
      variant).
- [ ] Plugin loading from `<exe-dir>/Plugins/Exporter/*.dll` still
      works (`ExporterPluginManagerTest`).

**Release gate:** `ExporterTest` passes. Both `Exporter.dll` (new
build) and `Exporter.dll` (legacy `.sln` build) are byte-compatible
at the function-export level (`dumpbin /exports` should match).

---

## Slice 3 — FileFilter/ (1-2 weeks)

**Why third:** zero new external deps; mostly internal refactors.
Large in code volume: ~10 source files.

**Files to create:**
- `FileFilter/CMakeLists.txt`

**Files to touch:**
- `FileFilter/UnifiedDiffParser.{hpp,cpp}` — no structural change; just
  ensure it still builds. The `boost::spirit` import is only a
  HTML-escape (which is in `Exporter/Html/`, not here). Verify.
- `FileFilter/LineFilter.{hpp,cpp}` — replace
  `boost::iostreams::mapped_file` with raw Win32
  `CreateFileMappingW` / `MapViewOfFile` / `UnmapViewOfFile`. ~30
  lines.
- `FileFilter/ReleaseCoverageFilter.{hpp,cpp}` + `RelocationsExtractor`
  — verify it builds. The relocation logic is Windows-specific and
  touches `IMAGE_BASE_RELOCATION` directly; no Boost involvement.
- `FileFilter/PathMatcher.{hpp,cpp}`, `FileFilter/File.{hpp,cpp}`,
  `FileFilter/UnifiedDiffCoverageFilter.{hpp,cpp}` — verify builds.

**Slice 3.5 — Tools/ followup (0.5 day, after Slice 3):**
- Port `Tools/MappedFile.cpp` to raw Win32 mmap (same recipe as
  `FileFilter/LineFilter.cpp`).
- Remove the `set_source_files_properties(... HEADER_FILE_ONLY TRUE)`
  carve-out from `Tools/CMakeLists.txt`.
- `Tools/` has zero Boost deps after this.

**Acceptance criteria:**
- [ ] `FileFilter.dll` builds in both configs via CMake.
- [ ] All `FileFilterTest` cases (~30) pass on the CMake build.
- [ ] `PathMatcherTest::PostFixAmgigousPath` (and 3 others) and
      `UnifiedDiffCoverageFilterTest::AmbiguousPathException` pass.
- [ ] `Tools.dll` rebuilds and still passes its dependencies.
- [ ] `cpp/` grep for `boost/` in `FileFilter/` returns no hits.

**Release gate:** `FileFilterTest` + `ToolsTest` (re-run) pass.

---

## Slice 4 — CppCoverage/ (2-3 weeks)

**Why fourth:** the largest and most consequential slice. This is
where `boost::program_options` is replaced with CLI11 — the
behavior-preserving CLI migration. Also drops the `boost::algorithm`
helpers and adds the DIA CMake setup.

**Files to create:**
- `CppCoverage/CMakeLists.txt`

**Files to touch:**
- `CppCoverage/ProgramOptions.cpp` — full rewrite to use CLI11. The
  19 user-facing flags + 5 hidden positionals map cleanly to
  `CLI::App` definitions. The `composing()` semantics map to
  `->take_all()` or `->expected(N, -1)`. The `?` and `:` embedded
  delimiters in `--unified_diff`, `--substitute_pdb_source_path`, and
  `--export_type` get `CLI::TypeValidator`s or `CheckedTransformer`s.
- `CppCoverage/OptionsParser.cpp` — rewrite to call CLI11. Keep the
  `IOptionParser` extension point (used by `ExportOptionParser`).
- `CppCoverage/ExportOptionParser.cpp` — verify it adapts to the
  new parser.
- `CppCoverage/CppCoverageTest/OptionsParser*.cpp` (50+ test cases) —
  these are the contract. They must pass without modification.
- `CppCoverage/DebugInformationEnumerator.cpp` — replace
  `ATL::CComPtr` with `wil::com_ptr_t`. The DIA consumer surface
  (8-10 COM calls) is small and contained.
- `CppCoverage/*.cpp` — drop `#include <boost/algorithm/string/...>`
  where `std::` equivalents exist. Use `std::filesystem` everywhere
  (already mostly the case; verify).
- `CppCoverage/UnifiedDiffCoverageFilterManager.{hpp,cpp}` — verify
  builds.

**DIA setup in CMake:**
```cmake
# DIA SDK ships with Visual Studio; the property sheets know the path.
# Replicate the include / lib discovery in CMake.
find_path(DIA_INCLUDE_DIR  "dia2.h" HINTS
    "${CMAKE_GENERATOR_INSTANCE_NAME}/DIA SDK/include")
find_library(DIA_LIB         NAMES diaguids
    HINTS "${CMAKE_GENERATOR_INSTANCE_NAME}/DIA SDK/lib/amd64"
          "${CMAKE_GENERATOR_INSTANCE_NAME}/DIA SDK/lib")
target_include_directories(CppCoverage PRIVATE ${DIA_INCLUDE_DIR})
target_link_libraries(CppCoverage PRIVATE ${DIA_LIB})
# Plus the in-tree msdia140.dll copy step (post-build xcopy).
add_custom_command(TARGET CppCoverage POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        "${CMAKE_CURRENT_SOURCE_DIR}/Dia/${CMAKE_VS_PLATFORM_NAME}/msdia140.dll"
        "$<TARGET_FILE_DIR:CppCoverage>/msdia140.dll")
```

**New deps:**
- CLI11 via FetchContent
- WIL via FetchContent (or vcpkg as `microsoft-wil`)

**Acceptance criteria:**
- [ ] `CppCoverage.dll` builds in both configs via CMake.
- [ ] All `CppCoverageTest` cases pass on the CMake build.
- [ ] All 20 `OptionsParserTest` cases pass.
- [ ] All 4 `OptionsParserConfigTest` cases pass.
- [ ] All 5 `OptionsParserPatternTest` cases pass.
- [ ] All 5 `OptionsParserUnifiedDiffTest` cases pass.
- [ ] All 8 `OptionsParserExportTest` cases pass.
- [ ] Manual smoke test: run the produced `OpenCppCoverage.exe` against
      `TestCoverageConsole.exe` and confirm the coverage report is
      correct.

**Release gate:** All 95+ `CppCoverageTest` cases pass; the manual
smoke test produces correct output; CLI flags all accept the same
arguments as before.

---

## Slice 5 — OpenCppCoverage/ (1-2 days)

**Why fifth:** thin CLI wrapper. Almost all the work was done in
`CppCoverage/`. This slice wires it all together.

**Files to create:**
- `OpenCppCoverage/CMakeLists.txt`

**Files to touch:**
- `OpenCppCoverage/main.cpp` — minor: any remaining boost includes.
- `OpenCppCoverage/OpenCppCoverage.cpp` — already updated in
  Slice 0 for the `LogLevel` enum.

**Acceptance criteria:**
- [ ] `OpenCppCoverage.exe` builds in both configs via CMake.
- [ ] `--help` output matches the legacy `--help` byte-identically
      (the OptionsParserTest contract enforces this implicitly).
- [ ] The exe runs the full end-to-end coverage flow against
      `TestCoverageConsole/TestBasic.exe` and produces a correct
      HTML report.

**Release gate:** End-to-end smoke test passes.

---

## Slice 6 — *Test partners (1 week)

**Why last:** all the production code is on CMake; now bring the
test projects over.

**Files to create:**
- `CppCoverageTest/CMakeLists.txt`
- `ExporterTest/CMakeLists.txt`
- `FileFilterTest/CMakeLists.txt`
- `OpenCppCoverageTest/CMakeLists.txt`
- `PluginTest/CMakeLists.txt`
- `ToolsTest/CMakeLists.txt`

**gtest setup:** `find_package(GTest REQUIRED)` from vcpkg, or
`FetchContent` of `google/googletest`. Add `add_test()` for each
executable, with `--gtest_filter=-CodeCoverageRunnerTest.OptimizedBuild`
and `--gtest_filter=-RelocationsExtractorTest.Extract` matching the
two CI skips.

**Test targets (TestCoverageConsole, TestCoverageSharedLib,
TestCoverageOptimizedBuild, TestCppCli):** these are the *target
binaries* the tests run coverage against, not test executables
themselves. They need CMake builds too.

**Poco replacement:** `OpenCppCoverageTest/OpenCppCoverageTestTools.cpp`
and `TestHelper/Tools.cpp` use `Poco::Process::launch` + `Poco::Pipe`.
Replace with `std::process::Command` (C++17/20; on C++17 use
`_popen` / `_pclose` directly).

**Acceptance criteria:**
- [ ] All test executables build via CMake.
- [ ] CTest runs the full suite and reports the same pass count
      (modulo the 2 CI skips) as the legacy `.sln` build.
- [ ] `OpenCppCoverageTest` end-to-end cases (16 of them) pass.
- [ ] No code in any test project still references Boost.

**Release gate:** Full CTest run passes. Compare pass count to
legacy `RunTests` baseline.

---

## Slice 7 — CI migration (1-2 days)

**Files to touch:**
- `.github/workflows/continuous-integration-workflow.yml`

**Changes:**
- Add a CMake build matrix alongside the legacy `.sln` build
  (initially as `continue-on-error: true`; remove after Slice 8
  is approved).
- Add `cmake -B build -S . -G "Visual Studio 17 2022" -A x64`.
- Add `cmake --build build --config Release --target
  OpenCppCoverage Tools Plugin Exporter FileFilter`.
- Add `cd build && ctest -C Release --output-on-failure`.

**Acceptance criteria:**
- [ ] Both builds run in CI; CMake is the gating one after Slice 8.
- [ ] Build time is comparable (≤ 110% of the legacy build time;
      the FetchContent cache should amortize after the first run).

**Release gate:** CI green for 5 consecutive days.

---

## Slice 8 — Legacy cleanup (1 day)

**Files to delete:**
- All `*.vcxproj` and `*.vcxproj.filters` files
- All `PropertySheets/*.props` files
- `CppCoverage.sln`
- `BuildThirdPartyDependencies.bat` and `InstallThirdPartyLibraries.ps1`
- `packages.config` files

**Files to touch:**
- `.gitignore` — drop the now-obsolete `*/Debug`, `*/Release`,
  `*.filters`, `*.user`, `*.ipch`, `*.sdf`, `*.suo`, `*.opensdf`
  entries; keep the CMake-related entries.
- `InstallThirdPartyLibraries.ps1` — replaced by vcpkg manifest mode.
- `Build/Dependencies/deploy_dependencies.py` — decide whether to
  port to a CMake equivalent or delete (investigate; if it's only
  used by `CreateRelease.bat`, replace with a CMake `install(...)`
  rule).

**Acceptance criteria:**
- [ ] No `.vcxproj` or `.vcxproj.filters` files remain in the tree.
- [ ] No `PropertySheets/` directory.
- [ ] `cmake -B build -S .` on a clean clone produces a complete
      `OpenCppCoverage.exe` and friends with no warnings about
      missing legacy build files.
- [ ] CI still green.

**Release gate:** This is the merge-to-master commit. After this
slice, the `modernize-cmake` branch merges to `master` and the
modernization is "shipped".

---

## Total Estimate

| Slice | Estimate | Status |
|---|---|---|
| 0 — Tools/ | 1 hour (actual) | ✅ done |
| 1 — Plugin/ | 1-2 days | pending |
| 2 — Exporter/ | 1-2 weeks | pending |
| 3 — FileFilter/ + 3.5 Tools followup | 1-2 weeks | pending |
| 4 — CppCoverage/ | 2-3 weeks | pending |
| 5 — OpenCppCoverage/ | 1-2 days | pending |
| 6 — *Test partners | 1 week | pending |
| 7 — CI migration | 1-2 days | pending |
| 8 — Legacy cleanup | 1 day | pending |
| **Total remaining** | **~6-9 weeks (1.5-2 person-months)** | |

The full-path estimate of 1.5-3 person-months from the feasibility
plan assumed the spike's time-per-line ratio. The more detailed
breakdown above lands in the same range, with the largest variance
in Slice 4 (CppCoverage) where the CLI11 + DIA port is the most
risk-bearing single piece of work.

## Tracking

Update this file as slices land. Mark each slice's checkbox when
complete. Add a "Lessons learned" section at the bottom of this file
as we go.

## References

- `MODERNIZATION_PLAN.md` — architecture decisions, scope, and risk
  register.
- `SPIKE_REPORT.md` — the Tools/ validation slice.
- `C:\Users\wendal\.claude\plans\enchanted-rolling-kite.md` — the
  feasibility evaluation.
