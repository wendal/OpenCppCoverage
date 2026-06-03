# PluginTest/CMakeLists.txt — modernized build for the Plugin unit tests.
#
# Slice 1 of the modernization (see MODERNIZATION_PLAN.md). gtest/gmock
# are pulled via FetchContent so this slice has no external setup.

include(FetchContent)
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.14.0
    GIT_SHALLOW    TRUE
)
# Static build: the legacy vcxproj imported a gmock DLL (with
# GTEST_LINKED_AS_SHARED_LIBRARY=1), but for the modernized CMake
# build we just need the static libs. (The fetched tree defaults
# to SHARED, so explicitly opt out.)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST    OFF CACHE BOOL "" FORCE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(PluginTest
    pch.cpp
    PluginTest.cpp
    Exporter/CoverageDataTest.cpp
    Exporter/FileCoverageTest.cpp
)

# ----------------------------------------------------------------------------
# Compile / link settings.

target_compile_features(PluginTest PRIVATE cxx_std_17)
set_target_properties(PluginTest PROPERTIES
    CXX_STANDARD          17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS        OFF
)

target_compile_definitions(PluginTest PRIVATE
    OPENCPPCOVERAGE_VERSION="0.9.9.0"
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    UNICODE
    _UNICODE
    # NOTE: the legacy build used GTEST_LINKED_AS_SHARED_LIBRARY=1
    # because gmock shipped as a DLL in the ThirdParty nupkg. For
    # the modernized CMake build we link gtest/gmock as static libs
    # (see BUILD_SHARED_LIBS=OFF above), so the dllimport is not
    # expected and this define is omitted.
    _SILENCE_TR1_NAMESPACE_DEPRECATION_WARNING
)

file(TO_NATIVE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/"  _project_dir_native)
file(TO_NATIVE_PATH "${CMAKE_SOURCE_DIR}/"          _solution_dir_native)
target_compile_definitions(PluginTest PRIVATE
    "PROJECT_DIR=R\"|(${_project_dir_native})|\""
    "SOLUTION_DIR=R\"|(${_solution_dir_native})|\""
    "TARGET_FILE_NAME=R\"|(PluginTest.exe)|\""
)

if(MSVC)
    target_compile_options(PluginTest PRIVATE
        /W3
        /WX
        /permissive-
        /utf-8
        /MP
        # gtest 1.14 ships with -W4; silence the noise it imports.
        /wd4251 /wd4275
    )
    target_precompile_headers(PluginTest PRIVATE pch.h)
    set_source_files_properties(pch.cpp PROPERTIES
        SKIP_PRECOMPILE_HEADERS ON)
endif()

# Repo root on the include path so tests can #include "Plugin/..." and
# (defensively) #include "CppCoverage/CppCoverageException.hpp".
target_include_directories(PluginTest PRIVATE
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Link Plugin.dll (for the types-under-test) and gtest/gmock.
target_link_libraries(PluginTest PRIVATE
    Plugin
    GTest::gtest
    GTest::gmock
)

# Console subsystem application.
set_target_properties(PluginTest PROPERTIES WIN32_EXECUTABLE OFF)

# CTest integration. No gtest_filter overrides needed for PluginTest
# (the two CI skips are for CppCoverageTest and FileFilterTest only).
include(GoogleTest)
gtest_discover_tests(PluginTest)
