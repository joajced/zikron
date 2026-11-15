set(CMAKE_C_COMPILER clang-19)
set(CMAKE_CXX_COMPILER clang++-19)

# Keep the location available in CMake's nested compiler checks.
if(NOT DEFINED ZIKRON_VCPKG_SCRIPTS)
  get_filename_component(ZIKRON_VCPKG_SCRIPTS "${CMAKE_TOOLCHAIN_FILE}/../.." ABSOLUTE)
endif()
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES ZIKRON_VCPKG_SCRIPTS)
include("${ZIKRON_VCPKG_SCRIPTS}/toolchains/linux.cmake")
