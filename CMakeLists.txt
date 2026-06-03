# Top-level CMakeLists.txt — Path A modernization spike.
#
# For the spike this only builds the Tools/ slice. Once the Tools/
# build path is validated, the other projects (CppCoverage, Exporter,
# FileFilter, Plugin, OpenCppCoverage, plus the *Test partners) get
# their own CMakeLists.txt under the same pattern.

cmake_minimum_required(VERSION 3.21)
project(OpenCppCoverage
    VERSION   0.9.9.0
    LANGUAGES CXX
)

if(NOT WIN32)
    message(FATAL_ERROR
        "OpenCppCoverage is Windows-only "
        "(uses the Win32 debugger API and the DIA SDK).")
endif()

# Build under MSVC, single-config or multi-config both fine.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Match the original solution's Unicode character set globally.
add_compile_definitions(UNICODE _UNICODE)

# Generate compile_commands.json for clangd / IDEs. Clangd is otherwise
# blind to compile flags and reports spurious diagnostics.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_subdirectory(Tools)
add_subdirectory(Plugin)

# Tests build after the production code they exercise.
enable_testing()
add_subdirectory(PluginTest)
