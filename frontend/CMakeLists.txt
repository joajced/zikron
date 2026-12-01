file(MAKE_DIRECTORY "${PROJECT_BINARY_DIR}/frontend")
find_program(ZIKRON_NODE NAMES node HINTS "$ENV{HOME}/.local/bin" REQUIRED)
get_filename_component(zikron_node_dir "${ZIKRON_NODE}" DIRECTORY)
find_program(ZIKRON_NPM NAMES npm HINTS "${zikron_node_dir}" REQUIRED)
set(zikron_npm
  "${CMAKE_COMMAND}" -E env "PATH=${zikron_node_dir}:$ENV{PATH}" "${ZIKRON_NPM}"
)
set(frontend_dist "${PROJECT_BINARY_DIR}/frontend-dist")

add_custom_command(
  OUTPUT "${PROJECT_BINARY_DIR}/frontend/npm-install.stamp"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "${PROJECT_SOURCE_DIR}/frontend/package.json"
    "${PROJECT_SOURCE_DIR}/frontend/package-lock.json"
    "${PROJECT_BINARY_DIR}/frontend"
  COMMAND ${zikron_npm} ci --no-audit --no-fund
  COMMAND "${CMAKE_COMMAND}" -E touch "${PROJECT_BINARY_DIR}/frontend/npm-install.stamp"
  DEPENDS "${PROJECT_SOURCE_DIR}/frontend/package.json" "${PROJECT_SOURCE_DIR}/frontend/package-lock.json"
  WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/frontend"
  COMMENT "Installing frontend dependencies"
  VERBATIM
)

file(GLOB_RECURSE frontend_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/frontend/src/*")
file(GENERATE OUTPUT "${PROJECT_BINARY_DIR}/frontend/sources.txt" CONTENT "${frontend_sources}")
add_custom_command(
  OUTPUT "${frontend_dist}/index.html"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "${PROJECT_SOURCE_DIR}/frontend/index.html"
    "${PROJECT_SOURCE_DIR}/frontend/vite.config.ts"
    "${PROJECT_SOURCE_DIR}/frontend/tsconfig.json"
    "${PROJECT_BINARY_DIR}/frontend"
  COMMAND "${CMAKE_COMMAND}" -E rm -rf "${PROJECT_BINARY_DIR}/frontend/src"
  COMMAND "${CMAKE_COMMAND}" -E copy_directory_if_different
    "${PROJECT_SOURCE_DIR}/frontend/src" "${PROJECT_BINARY_DIR}/frontend/src"
  COMMAND "${CMAKE_COMMAND}" -E env "VITE_ZIKRON_VERSION=${PROJECT_VERSION}"
    ${zikron_npm} run build -- --outDir "${frontend_dist}" --emptyOutDir
  DEPENDS
    "${PROJECT_BINARY_DIR}/frontend/npm-install.stamp"
    "${PROJECT_SOURCE_DIR}/frontend/index.html"
    "${PROJECT_SOURCE_DIR}/frontend/vite.config.ts"
    "${PROJECT_SOURCE_DIR}/frontend/tsconfig.json"
    "${PROJECT_BINARY_DIR}/frontend/sources.txt"
    ${frontend_sources}
  WORKING_DIRECTORY "${PROJECT_BINARY_DIR}/frontend"
  COMMENT "Building the Svelte frontend"
  VERBATIM
)

set_source_files_properties("${frontend_dist}/index.html" PROPERTIES HEADER_FILE_ONLY TRUE)
target_sources(zikron PRIVATE "${frontend_dist}/index.html")
