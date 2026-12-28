cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" OFF)
option(ENABLE_QT "Use Qt functionality" OFF)

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE PLUGIN_VERSION="${PLUGIN_VERSION}")

target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src/animation.cpp
    src/animation.hpp
    src/audio-level.cpp
    src/audio-level.hpp
    src/discord-login.cpp
    src/discord-login.hpp
    src/discord-platform.hpp
    src/discord-session.cpp
    src/discord-session.hpp
    src/easy-pngtuber-source.cpp
    src/easy-pngtuber-source.hpp
    src/guard.hpp
    src/image-header.cpp
    src/image-header.hpp
    src/motion.cpp
    src/motion.hpp
    src/plugin-main.cpp
    src/pose.cpp
    src/pose.hpp
)

if(WIN32)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/discord-platform-win.cpp)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE crypt32 winhttp)
elseif(APPLE)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/discord-platform-unix.cpp src/discord-secrets-mac.cpp)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE curl "-framework CoreFoundation" "-framework Security")
else()
  find_package(CURL REQUIRED)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(LIBSECRET REQUIRED IMPORTED_TARGET libsecret-1)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/discord-platform-unix.cpp src/discord-secrets-linux.cpp)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE CURL::libcurl PkgConfig::LIBSECRET)
endif()

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

if(WIN32)
  set(_package_dir "${CMAKE_BINARY_DIR}/package/$<CONFIG>")
  set(_package_stage "${_package_dir}/stage")
  set(_package_zip "${_name}-${PROJECT_VERSION}-windows-x64.zip")

  add_custom_command(
    TARGET ${CMAKE_PROJECT_NAME}
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${_package_dir}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_package_stage}/${_name}/data"
    COMMAND
      ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:${CMAKE_PROJECT_NAME}>"
      "${_package_stage}/${_name}/$<TARGET_FILE_NAME:${CMAKE_PROJECT_NAME}>"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/data" "${_package_stage}/${_name}/data"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE" "${_package_stage}/${_name}/LICENSE"
    COMMAND
      ${CMAKE_COMMAND} -E chdir "${_package_stage}" ${CMAKE_COMMAND} -E tar cf "../${_package_zip}" --format=zip --
      "${_name}"
    COMMENT "Packaging ${_package_zip} in ${_package_dir}"
    VERBATIM
  )
endif()
