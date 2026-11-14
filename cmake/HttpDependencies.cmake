include(FetchContent)

function(zikron_fetch_http_dependencies)
  set(BUILD_TESTING OFF)
  set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
  # Build C++ dependencies with our Clang/libc++ toolchain.
  set(JSONCPP_WITH_TESTS OFF CACHE BOOL "" FORCE)
  set(JSONCPP_WITH_POST_BUILD_UNITTEST OFF CACHE BOOL "" FORCE)
  set(JSONCPP_WITH_EXAMPLE OFF CACHE BOOL "" FORCE)
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  set(BUILD_OBJECT_LIBS OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(jsoncpp
    GIT_REPOSITORY https://github.com/open-source-parsers/jsoncpp.git
    GIT_TAG 89e2973c754a9c02a49974d839779b151e95afd6 # 1.9.6
  )
  FetchContent_MakeAvailable(jsoncpp)
  list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/modules")
  set(BUILD_CTL OFF CACHE BOOL "" FORCE)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(BUILD_ORM OFF CACHE BOOL "" FORCE)
  set(BUILD_BROTLI OFF CACHE BOOL "" FORCE)
  set(BUILD_YAML_CONFIG OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(drogon
    GIT_REPOSITORY https://github.com/drogonframework/drogon.git
    GIT_TAG a22956b82b6b221ceeff83913c3014ce0d048555 # v1.9.11
    GIT_SUBMODULES trantor
  )
  FetchContent_MakeAvailable(drogon)

endfunction()
zikron_fetch_http_dependencies()
