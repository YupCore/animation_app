cmake_minimum_required(VERSION 3.14)
project(runner LANGUAGES CXX)

# Define the application target. To change its name, change BINARY_NAME in the
# top-level CMakeLists.txt, not the value here, or `flutter run` will no longer
# work.
#
# Any new source files that you add to the application should be added here.
add_executable(${BINARY_NAME} WIN32
  "flutter_window.cpp"
  "main.cpp"
  "utils.cpp"
  "win32_window.cpp"
  "engine_plugin.cpp"
  "file_dialog_plugin.cpp"
  "debug_viewport_window.cpp"
  "global_color_picker_plugin.cpp"
  "${FLUTTER_MANAGED_DIR}/generated_plugin_registrant.cc"
  "Runner.rc"
  "runner.exe.manifest"
)

# Apply the standard set of build settings. This can be removed for applications
# that need different build settings.
apply_standard_settings(${BINARY_NAME})

# Add preprocessor definitions for the build version.
target_compile_definitions(${BINARY_NAME} PRIVATE "FLUTTER_VERSION=\"${FLUTTER_VERSION}\"")
target_compile_definitions(${BINARY_NAME} PRIVATE "FLUTTER_VERSION_MAJOR=${FLUTTER_VERSION_MAJOR}")
target_compile_definitions(${BINARY_NAME} PRIVATE "FLUTTER_VERSION_MINOR=${FLUTTER_VERSION_MINOR}")
target_compile_definitions(${BINARY_NAME} PRIVATE "FLUTTER_VERSION_PATCH=${FLUTTER_VERSION_PATCH}")
target_compile_definitions(${BINARY_NAME} PRIVATE "FLUTTER_VERSION_BUILD=${FLUTTER_VERSION_BUILD}")

# Disable Windows macros that collide with C++ standard library functions.
target_compile_definitions(${BINARY_NAME} PRIVATE "NOMINMAX")

# Add dependency libraries and include directories. Add any application-specific
# dependencies here.
target_link_libraries(${BINARY_NAME} PRIVATE flutter flutter_wrapper_app flutter_wrapper_plugin)
target_link_libraries(${BINARY_NAME} PRIVATE "dwmapi.lib")
target_link_libraries(${BINARY_NAME} PRIVATE "ole32.lib" "shell32.lib" "uuid.lib")
target_link_libraries(${BINARY_NAME} PRIVATE AnimationAPP opengl32 gdi32)
target_include_directories(${BINARY_NAME} PRIVATE "${CMAKE_SOURCE_DIR}")

add_custom_command(TARGET ${BINARY_NAME} POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    $<TARGET_FILE:AnimationAPP>
    $<TARGET_FILE_DIR:${BINARY_NAME}>
  COMMENT "Copying AnimationAPP.dll to output directory"
)

add_custom_command(TARGET ${BINARY_NAME} POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/../EngineCore/assets"
    "$<TARGET_FILE_DIR:${BINARY_NAME}>/assets"
  COMMENT "Copying EngineCore assets to output directory"
)

# Copy ffmpeg runtime DLLs next to the application executable so the dynamic
# loader can find them when the engine shared library is loaded.
add_custom_command(TARGET ${BINARY_NAME} POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_SOURCE_DIR}/../EngineCore/vendor/ffmpeg-win64-lgpl/bin/avformat-62.dll"
    "${CMAKE_SOURCE_DIR}/../EngineCore/vendor/ffmpeg-win64-lgpl/bin/avcodec-62.dll"
    "${CMAKE_SOURCE_DIR}/../EngineCore/vendor/ffmpeg-win64-lgpl/bin/avutil-60.dll"
    "${CMAKE_SOURCE_DIR}/../EngineCore/vendor/ffmpeg-win64-lgpl/bin/swscale-9.dll"
    "${CMAKE_SOURCE_DIR}/../EngineCore/vendor/ffmpeg-win64-lgpl/bin/swresample-6.dll"
    $<TARGET_FILE_DIR:${BINARY_NAME}>
  COMMENT "Copying ffmpeg runtime DLLs to application output directory"
)

# Run the Flutter tool portions of the build. This must not be removed.
add_dependencies(${BINARY_NAME} flutter_assemble)
