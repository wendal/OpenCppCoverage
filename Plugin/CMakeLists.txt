# Plugin/CMakeLists.txt — modernized build for the Plugin DLL.
#
# Slice 1 of the modernization (see MODERNIZATION_PLAN.md / DEV_SCHEDULE.md).
# Zero Boost dependencies in this module — the translation from
# Plugin.vcxproj is mostly cosmetic.

add_library(Plugin SHARED
    stdafx.cpp
    Exporter/CoverageData.cpp
    Exporter/FileCoverage.cpp
    Exporter/LineCoverage.cpp
    Exporter/ModuleCoverage.cpp

    Exporter/CoverageData.hpp
    Exporter/FileCoverage.hpp
    Exporter/IExportPlugin.hpp
    Exporter/LineCoverage.hpp
    Exporter/ModuleCoverage.hpp
    OptionsParserException.hpp
    PluginExport.hpp
    stdafx.h
)

# ----------------------------------------------------------------------------
# Compile / link settings — translation of PropertySheets/Default.props
# plus the per-config blocks of Plugin.vcxproj.

target_compile_features(Plugin PRIVATE cxx_std_17)
set_target_properties(Plugin PROPERTIES
    CXX_STANDARD          17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS        OFF
)

target_compile_definitions(Plugin PRIVATE
    OPENCPPCOVERAGE_VERSION="0.9.9.0"
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    WIN32
    _WINDOWS
    _USRDLL
    PLUGIN_EXPORTS
    UNICODE
    _UNICODE
)

file(TO_NATIVE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/" _project_dir_native)
file(TO_NATIVE_PATH "${CMAKE_SOURCE_DIR}/"         _solution_dir_native)
target_compile_definitions(Plugin PRIVATE
    "PROJECT_DIR=R\"|(${_project_dir_native})|\""
    "SOLUTION_DIR=R\"|(${_solution_dir_native})|\""
    "TARGET_FILE_NAME=R\"|(Plugin.dll)|\""
)

if(MSVC)
    target_compile_options(Plugin PRIVATE
        /W3
        /WX
        /permissive-
        /utf-8
        /MP
    )
    target_precompile_headers(Plugin PRIVATE stdafx.h)
    set_source_files_properties(stdafx.cpp PROPERTIES
        SKIP_PRECOMPILE_HEADERS ON)
endif()

# Public interface (sibling projects include "Plugin/Exporter/..." so
# repo root must be on the include path).
target_include_directories(Plugin
    PUBLIC  ${CMAKE_SOURCE_DIR}
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)

# Windows subsystem; no other libs to link.
set_target_properties(Plugin PROPERTIES WIN32_EXECUTABLE OFF)
