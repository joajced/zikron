# Drogon's find module would otherwise select the system libstdc++ build.
if(NOT TARGET jsoncpp_static)
  message(FATAL_ERROR "Fetch JsonCpp before configuring Drogon")
endif()
add_library(Jsoncpp_lib ALIAS jsoncpp_static)
set(JSONCPP_INCLUDE_DIRS "${jsoncpp_SOURCE_DIR}/include")
set(Jsoncpp_FOUND TRUE)
set(JSONCPP_FOUND TRUE)
