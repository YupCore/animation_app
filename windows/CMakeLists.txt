# Project-level configuration.
cmake_minimum_required(VERSION 3.14)
project(animation_app LANGUAGES CXX)

# The name of the executable created for the application. Change this to change
# the on-disk name of your application.
set(BINARY_NAME "animation_app")

# Explicitly opt in to modern CMake behaviors to avoid warnings with recent
# versions of CMake.
cmake_policy(VERSION 3.14...3.25)

# Define build configuration option.
get_property(IS_MULTICONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(IS_MULTICONFIG)
  set(CMAKE_CONFIGURATION_TYPES "Debug;Profile;Release"
    CACHE STRING "" FORCE)
else()
  if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Debug" CACHE
      STRING "Flutter build mode" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
      "Debug" "Profile" "Release")
  endif()
endif()
# Define settings for the Profile build mode.
set(CMAKE_EXE_LINKER_FLAGS_PROFILE "${CMAKE_EXE_LINKER_FLAGS_RELEASE}")
set(CMAKE_SHARED_LINKER_FLAGS_PROFILE "${CMAKE_SHARED_LINKER_FLAGS_RELEASE}")
set(CMAKE_C_FLAGS_PROFILE "${CMAKE_C_FLAGS_RELEASE}")
set(CMAKE_CXX_FLAGS_PROFILE "${CMAKE_CXX_FLAGS_RELEASE}")

# Use Unicode for all projects.
add_definitions(-DUNICODE -D_UNICODE)

# Compilation settings that should be applied to most targets.
#
# Be cautious about adding new options here, as plugins use this function by
# default. In most cases, you should add new options to specific targets instead
# of modifying this function.
function(APPLY_STANDARD_SETTINGS TARGET)
  target_compile_features(${TARGET} PUBLIC cxx_std_17)
  target_compile_options(${TARGET} PRIVATE /W4 /WX /wd"4100")
  target_compile_options(${TARGET} PRIVATE /EHsc)
  target_compile_definitions(${TARGET} PRIVATE "_HAS_EXCEPTIONS=0")
  target_compile_definitions(${TARGET} PRIVATE "$<$<CONFIG:Debug>:_DEBUG>")
endfunction()

# Flutter library and tool build rules.
set(FLUTTER_MANAGED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/flutter")
add_subdirectory(${FLUTTER_MANAGED_DIR})

# EngineCore native rendering library.
# Built as an isolated ExternalProject using Ninja + MSVC. Ninja keeps
# compile_commands.json available for clangd while cl.exe matches Flutter's
# Windows toolchain.
include(ExternalProject)

set(_engine_src "${CMAKE_CURRENT_SOURCE_DIR}/../EngineCore")
set(_engine_bin "${CMAKE_BINARY_DIR}/EngineCore-out")
get_filename_component(_engine_msvc_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)

# Optional fallback to Ninja bundled with Visual Studio.
get_filename_component(_vs_ninja_dir
  "${_engine_msvc_bin}/../../../../../../../Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja"
  ABSOLUTE
)
find_program(NINJA_EXECUTABLE ninja REQUIRED
  HINTS
    ENV NINJA_DIR
    "${_vs_ninja_dir}"
)

# Map Flutter multi-config to a single build type for the Ninja child project.
# flutter build windows --debug  → CMAKE_BUILD_TYPE=Debug (default here)
# flutter build windows --release → override with -DENGINE_BUILD_TYPE=Release
if(NOT DEFINED ENGINE_BUILD_TYPE)
  set(ENGINE_BUILD_TYPE "Debug")
endif()

ExternalProject_Add(EngineCoreProject
  SOURCE_DIR    "${_engine_src}"
  BINARY_DIR    "${_engine_bin}"
  # Use CONFIGURE_COMMAND to prevent CMake from appending the outer VS
  # generator args ("-GVisual Studio 18 2026" -Ax64) after our -G Ninja.
  CONFIGURE_COMMAND
    "${CMAKE_COMMAND}"
    -G Ninja
    "-DCMAKE_MAKE_PROGRAM=${NINJA_EXECUTABLE}"
    "-DCMAKE_C_COMPILER=${_engine_msvc_bin}/cl.exe"
    "-DCMAKE_CXX_COMPILER=${_engine_msvc_bin}/cl.exe"
    "-DCMAKE_LINKER=${_engine_msvc_bin}/link.exe"
    "-DCMAKE_AR=${_engine_msvc_bin}/lib.exe"
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    "-DCMAKE_BUILD_TYPE=${ENGINE_BUILD_TYPE}"
    -DPLATFORM_DESKTOP=ON
    -S "${_engine_src}"
    -B "${_engine_bin}"
  BUILD_COMMAND
    "${CMAKE_COMMAND}" --build "${_engine_bin}" --config "${ENGINE_BUILD_TYPE}"
  BUILD_BYPRODUCTS
    "${_engine_bin}/AnimationAPP.dll"
    "${_engine_bin}/AnimationAPP.lib"
  INSTALL_COMMAND  ""
  # Always invoke the child build; Ninja keeps this incremental while ensuring
  # EngineCore source/header edits are not hidden behind a stale imported DLL.
  BUILD_ALWAYS     TRUE
)

add_library(AnimationAPP SHARED IMPORTED GLOBAL)
add_dependencies(AnimationAPP EngineCoreProject)
set_target_properties(AnimationAPP PROPERTIES
  IMPORTED_LOCATION             "${_engine_bin}/AnimationAPP.dll"
  IMPORTED_IMPLIB               "${_engine_bin}/AnimationAPP.lib"
  INTERFACE_INCLUDE_DIRECTORIES "${_engine_src}/include"
)

# Application build; see runner/CMakeLists.txt.
add_subdirectory("runner")


# Generated plugin build rules, which manage building the plugins and adding
# them to the application.
include(flutter/generated_plugins.cmake)


# === Installation ===
# Support files are copied into place next to the executable, so that it can
# run in place. This is done instead of making a separate bundle (as on Linux)
# so that building and running from within Visual Studio will work.
set(BUILD_BUNDLE_DIR "$<TARGET_FILE_DIR:${BINARY_NAME}>")
# Make the "install" step default, as it's required to run.
set(CMAKE_VS_INCLUDE_INSTALL_TO_DEFAULT_BUILD 1)
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
  set(CMAKE_INSTALL_PREFIX "${BUILD_BUNDLE_DIR}" CACHE PATH "..." FORCE)
endif()

set(INSTALL_BUNDLE_DATA_DIR "${CMAKE_INSTALL_PREFIX}/data")
set(INSTALL_BUNDLE_LIB_DIR "${CMAKE_INSTALL_PREFIX}")

install(TARGETS ${BINARY_NAME} RUNTIME DESTINATION "${CMAKE_INSTALL_PREFIX}"
  COMPONENT Runtime)

install(FILES "${FLUTTER_ICU_DATA_FILE}" DESTINATION "${INSTALL_BUNDLE_DATA_DIR}"
  COMPONENT Runtime)

install(FILES "${FLUTTER_LIBRARY}" DESTINATION "${INSTALL_BUNDLE_LIB_DIR}"
  COMPONENT Runtime)

if(PLUGIN_BUNDLED_LIBRARIES)
  install(FILES "${PLUGIN_BUNDLED_LIBRARIES}"
    DESTINATION "${INSTALL_BUNDLE_LIB_DIR}"
    COMPONENT Runtime)
endif()

# Copy the native assets provided by the build.dart from all packages.
set(NATIVE_ASSETS_DIR "${PROJECT_BUILD_DIR}native_assets/windows/")

install(DIRECTORY "${NATIVE_ASSETS_DIR}"
   DESTINATION "${INSTALL_BUNDLE_LIB_DIR}"
   COMPONENT Runtime
   OPTIONAL)

# Fully re-copy the assets directory on each build to avoid having stale files
# from a previous install.
set(FLUTTER_ASSET_DIR_NAME "flutter_assets")
install(CODE "
  file(REMOVE_RECURSE \"${INSTALL_BUNDLE_DATA_DIR}/${FLUTTER_ASSET_DIR_NAME}\")
  " COMPONENT Runtime)
install(DIRECTORY "${PROJECT_BUILD_DIR}/${FLUTTER_ASSET_DIR_NAME}"
  DESTINATION "${INSTALL_BUNDLE_DATA_DIR}" COMPONENT Runtime)

# Install the AOT library on non-Debug builds only.
install(FILES "${AOT_LIBRARY}" DESTINATION "${INSTALL_BUNDLE_DATA_DIR}"
  CONFIGURATIONS Profile;Release
  COMPONENT Runtime)
