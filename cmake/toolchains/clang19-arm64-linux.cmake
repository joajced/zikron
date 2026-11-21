set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(CMAKE_C_COMPILER clang-19)
set(CMAKE_CXX_COMPILER clang++-19)
set(CMAKE_C_COMPILER_TARGET aarch64-linux-gnu)
set(CMAKE_CXX_COMPILER_TARGET aarch64-linux-gnu)
set(CMAKE_ASM_COMPILER clang-19)
set(CMAKE_ASM_FLAGS_INIT "--target=aarch64-linux-gnu")

set(ZIKRON_ARM64_LIBCXX_ROOT "$ENV{ZIKRON_ARM64_LIBCXX_ROOT}")
if(NOT ZIKRON_ARM64_LIBCXX_ROOT)
  set(ZIKRON_ARM64_LIBCXX_ROOT "$ENV{HOME}/.local/share/zikron/arm64-libcxx19")
endif()
if(NOT EXISTS "${ZIKRON_ARM64_LIBCXX_ROOT}/usr/lib/llvm-19/lib/libc++.a")
  message(FATAL_ERROR "ARM64 libc++ is missing. Run bash scripts/setup-raspi4-arm64-toolchain.sh in WSL.")
endif()

# Static C++ runtimes keep the Pi independent of WSL's libc++ package version.
# glibc remains dynamic, using the Ubuntu 24.04 baseline.
string(APPEND CMAKE_C_FLAGS_INIT " --target=aarch64-linux-gnu")
string(APPEND CMAKE_CXX_FLAGS_INIT " --target=aarch64-linux-gnu -stdlib=libc++ -static-libstdc++ -nostdinc++ -isystem ${ZIKRON_ARM64_LIBCXX_ROOT}/usr/lib/llvm-19/include/c++/v1")
string(APPEND CMAKE_EXE_LINKER_FLAGS_INIT " -L${ZIKRON_ARM64_LIBCXX_ROOT}/usr/lib/llvm-19/lib")
set(CMAKE_CXX_STANDARD_LIBRARIES_INIT "-Wl,-Bstatic -lc++ -lc++abi -lunwind -Wl,-Bdynamic")

# Libraries/includes come from target roots; programs (CMake, Node, etc.) run on WSL.
list(APPEND CMAKE_FIND_ROOT_PATH "/usr/aarch64-linux-gnu" "${ZIKRON_ARM64_LIBCXX_ROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES ZIKRON_ARM64_LIBCXX_ROOT)
