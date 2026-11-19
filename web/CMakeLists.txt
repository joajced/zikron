find_program(ZIKRON_NODE NAMES node HINTS "$ENV{HOME}/.local/bin" REQUIRED)
get_filename_component(zikron_node_dir "${ZIKRON_NODE}" DIRECTORY)
find_program(ZIKRON_NPM NAMES npm HINTS "${zikron_node_dir}" REQUIRED)
set(zikron_npm
  "${CMAKE_COMMAND}" -E env "PATH=${zikron_node_dir}:$ENV{PATH}" "${ZIKRON_NPM}"
)
set(web_dist "${PROJECT_BINARY_DIR}/web-dist")

add_custom_command(
  OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/npm-install.stamp"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/package.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/package-lock.json"
    "${CMAKE_CURRENT_BINARY_DIR}"
  COMMAND ${zikron_npm} ci --no-audit --no-fund
  COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_CURRENT_BINARY_DIR}/npm-install.stamp"
  DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/package.json" "${CMAKE_CURRENT_SOURCE_DIR}/package-lock.json"
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "Installing frontend dependencies"
  VERBATIM
)

file(GLOB_RECURSE web_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*")
add_custom_command(
  OUTPUT "${web_dist}/index.html"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/index.html"
    "${CMAKE_CURRENT_SOURCE_DIR}/vite.config.ts"
    "${CMAKE_CURRENT_SOURCE_DIR}/tsconfig.json"
    "${CMAKE_CURRENT_BINARY_DIR}"
  COMMAND "${CMAKE_COMMAND}" -E copy_directory_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_BINARY_DIR}/src"
  COMMAND ${zikron_npm} run build -- --outDir "${web_dist}" --emptyOutDir
  DEPENDS
    "${CMAKE_CURRENT_BINARY_DIR}/npm-install.stamp"
    "${CMAKE_CURRENT_SOURCE_DIR}/index.html"
    "${CMAKE_CURRENT_SOURCE_DIR}/vite.config.ts"
    "${CMAKE_CURRENT_SOURCE_DIR}/tsconfig.json"
    ${web_sources}
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "Building the Svelte frontend"
  VERBATIM
)

add_custom_target(zikron_web DEPENDS "${web_dist}/index.html")
