# Tools/CMakeLists.txt — modernized build for the Tools DLL.
#
# This is the Path A spike target: replaces Tools/Tools.vcxproj and
# the PropertySheets/{Default,Boost}.props it imported, with:
#
#   * spdlog (downloaded via FetchContent — no vcpkg needed for this slice).
#   * No Boost dependency at all (Log.cpp is now spdlog; MappedFile.cpp
#     still uses boost::iostreams::mapped_file and is excluded from this
#     spike target — see SPIKE_REPORT.md for the follow-up port).
#
# After the spike is accepted, the rest of the projects move to CMake
# with the same recipe (FetchContent for new deps, vcpkg.json manifest
# mode for the legacy Boost/Protobuf surface still in use elsewhere).

# ----------------------------------------------------------------------------
# spdlog — fetched at configure time so this spike has no external setup.
# In the final modernization we'd resolve spdlog via vcpkg too; FetchContent
# is the most self-contained way to prove the migration.
include(FetchContent)
FetchContent_Declare(
    spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG        v1.14.1
    GIT_SHALLOW    TRUE
)
set(SPDLOG_BUILD_SHARED  OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_TESTS   OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(spdlog)

# ----------------------------------------------------------------------------
# Tools.dll target.
#
# Sources mirror the <ClCompile> list in the original Tools.vcxproj minus
# MappedFile.cpp (see SPIKE_REPORT.md "Out of scope for this spike").
add_library(Tools SHARED
    dllmain.cpp
    ExceptionBase.cpp
    Log.cpp
    MiniDump.cpp
    PEFileHeader.cpp
    ProcessMemory.cpp
    ScopedAction.cpp
    stdafx.cpp
    Tool.cpp
    UniquePath.cpp
    WarningManager.cpp

    # Headers listed so they appear in IDE solution explorers.
    ExceptionBase.hpp
    Log.hpp
    MiniDump.hpp
    PEFileHeader.hpp
    ProcessMemory.hpp
    ScopedAction.hpp
    ToolsExport.hpp
    ToolsException.hpp
    stdafx.h
    Tool.hpp
    UniquePath.hpp
    WarningManager.hpp
)

# Mark the boost-using source as excluded for this spike so we can prove
# the build path end-to-end without a Boost dep. To re-enable, add it back
# to the source list above and add `target_link_libraries(Tools PRIVATE
# Boost::iostreams)` once Boost is wired in via vcpkg.json.
set_source_files_properties(MappedFile.cpp PROPERTIES HEADER_FILE_ONLY TRUE)

# ----------------------------------------------------------------------------
# Compile / link settings — translation of PropertySheets/Default.props
# and the per-config <ClCompile>/<Link> blocks of Tools.vcxproj.

target_compile_features(Tools PRIVATE cxx_std_17)
set_target_properties(Tools PROPERTIES
    CXX_STANDARD          17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS        OFF
)

# Preprocessor defines that used to live in Default.props + per-config
# blocks of Tools.vcxproj.
target_compile_definitions(Tools PRIVATE
    OPENCPPCOVERAGE_VERSION="0.9.9.0"
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    WIN32
    _WINDOWS
    _USRDLL
    TOOLS_EXPORTS
    UNICODE
    _UNICODE
)
# The PROJECT_DIR / SOLUTION_DIR / OUT_DIR macros that Default.props injects
# via R"|(...)|" raw string syntax. Spelled with native separators so the
# embedded paths match what MSBuild produced.
file(TO_NATIVE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/" _project_dir_native)
file(TO_NATIVE_PATH "${CMAKE_SOURCE_DIR}/"         _solution_dir_native)
target_compile_definitions(Tools PRIVATE
    "PROJECT_DIR=R\"|(${_project_dir_native})|\""
    "SOLUTION_DIR=R\"|(${_solution_dir_native})|\""
    "TARGET_FILE_NAME=R\"|(Tools.dll)|\""
)

if(MSVC)
    target_compile_options(Tools PRIVATE
        /W3       # matches Tools.vcxproj <WarningLevel>Level3
        /WX       # matches Default.props <TreatWarningAsError>true
        /permissive-      # <ConformanceMode>true</ConformanceMode>
        /utf-8
        /MP
    )
    # Tools.vcxproj <SubSystem>Windows</SubSystem>
    set_target_properties(Tools PROPERTIES WIN32_EXECUTABLE OFF)

    # PCH (replaces <PrecompiledHeader>Use</PrecompiledHeader>).
    target_precompile_headers(Tools PRIVATE stdafx.h)
    # dllmain.cpp and stdafx.cpp didn't use the PCH in the .vcxproj.
    set_source_files_properties(dllmain.cpp stdafx.cpp PROPERTIES
        SKIP_PRECOMPILE_HEADERS ON)
endif()

# So that #include "Tools/Log.hpp" works from sibling projects, and
# #include "Log.hpp" works from within Tools/ itself.
target_include_directories(Tools
    PUBLIC  ${CMAKE_SOURCE_DIR}      # repo root: enables "Tools/Log.hpp" form
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)

# System libs the .vcxproj linked via <AdditionalDependencies>.
target_link_libraries(Tools PRIVATE
    DbgHelp
    Psapi
    spdlog::spdlog_header_only   # header-only for simplest static linking
)
