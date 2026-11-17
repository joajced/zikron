set(zikron_vcpkg_root "$ENV{VCPKG_ROOT}")
if(NOT zikron_vcpkg_root)
  set(zikron_vcpkg_root "$ENV{HOME}/.local/share/vcpkg")
endif()
if(NOT EXISTS "${zikron_vcpkg_root}/scripts/buildsystems/vcpkg.cmake")
  message(FATAL_ERROR "Install vcpkg in WSL at ~/.local/share/vcpkg or set VCPKG_ROOT to its WSL path.")
endif()
# Visual Studio exports Clang-specific debug flags. vcpkg also checks
# the host compiler (GCC), so use triplet flags for package builds.
set(zikron_saved_cflags "$ENV{CFLAGS}")
set(zikron_saved_cxxflags "$ENV{CXXFLAGS}")
unset(ENV{CFLAGS})
unset(ENV{CXXFLAGS})

include("${zikron_vcpkg_root}/scripts/buildsystems/vcpkg.cmake")

set(ENV{CFLAGS} "${zikron_saved_cflags}")
set(ENV{CXXFLAGS} "${zikron_saved_cxxflags}")
unset(zikron_saved_cflags)
unset(zikron_saved_cxxflags)
