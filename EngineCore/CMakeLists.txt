cmake_minimum_required(VERSION 3.16)
project(AnimationAPP LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON CACHE BOOL "Generate compile_commands.json for clangd" FORCE)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

option(ENGINECORE_BUILD_TESTS "Build EngineCore unit tests" OFF)

# Common assets source path
set(ASSETS_SRC "${CMAKE_CURRENT_SOURCE_DIR}/assets")

# --- DEPENDENCY CONFIGURATION ---

# json setup

set(JSON_BuildTests OFF CACHE INTERNAL "" FORCE)
add_subdirectory(vendor/json EXCLUDE_FROM_ALL)

# ffmpeg setup (Windows prebuilt, dynamic link)
# Vendored prebuilt at vendor/ffmpeg-win64-lgpl/. MSVC-style .lib import
# libraries live in bin/ alongside the versioned runtime DLLs. Other platforms
# are not wired up; ffmpeg is a Windows-only dependency for now.
if(WIN32)
    set(FFMPEG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vendor/ffmpeg-win64-lgpl")
    set(FFMPEG_BIN_DIR "${FFMPEG_DIR}/bin")
    set(FFMPEG_INCLUDE_DIR "${FFMPEG_DIR}/include")

    set(FFMPEG_IMPORT_LIBS
        "${FFMPEG_BIN_DIR}/avformat.lib"
        "${FFMPEG_BIN_DIR}/avcodec.lib"
        "${FFMPEG_BIN_DIR}/avutil.lib"
        "${FFMPEG_BIN_DIR}/swscale.lib"
        "${FFMPEG_BIN_DIR}/swresample.lib"
    )

    # Runtime DLLs to copy next to AnimationAPP.dll after build.
    # Versioned file names match the prebuilt tree; update if the vendor is
    # refreshed to a new ffmpeg release.
    set(FFMPEG_RUNTIME_DLLS
        "${FFMPEG_BIN_DIR}/avformat-62.dll"
        "${FFMPEG_BIN_DIR}/avcodec-62.dll"
        "${FFMPEG_BIN_DIR}/avutil-60.dll"
        "${FFMPEG_BIN_DIR}/swscale-9.dll"
        "${FFMPEG_BIN_DIR}/swresample-6.dll"
    )
else()
    set(FFMPEG_IMPORT_LIBS "")
    set(FFMPEG_RUNTIME_DLLS "")
endif()

# zlib setup

option(ZLIB_BUILD_EXAMPLES "Build ZLib examples" OFF)
set(ZLIB_BUILD_TESTING OFF CACHE BOOL "Disable ZLib tests" FORCE)
add_subdirectory(vendor/zlib EXCLUDE_FROM_ALL)

add_library(ZLIB::ZLIB ALIAS zlibstatic)

# Ensure downstream find_package(ZLIB) resolves to vendored zlib.
set(ZLIB_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/vendor/zlib" CACHE PATH "" FORCE)
set(ZLIB_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vendor/zlib" CACHE PATH "" FORCE)
set(ZLIB_LIBRARY zlibstatic CACHE STRING "" FORCE)

# libzip setup
set(ENABLE_BZIP2 OFF CACHE BOOL "Disable BZip2" FORCE)
set(ENABLE_LZMA  OFF CACHE BOOL "Disable LZMA"  FORCE)
set(ENABLE_ZSTD  OFF CACHE BOOL "Disable Zstd"  FORCE)
set(ENABLE_FDOPEN  OFF CACHE INTERNAL "" FORCE)
set(LIBZIP_DO_INSTALL OFF CACHE BOOL "Disable libzip install to avoid export errors" FORCE)
set(BUILD_TOOLS    OFF CACHE INTERNAL "" FORCE)
set(BUILD_REGRESS  OFF CACHE INTERNAL "" FORCE)
set(BUILD_OSSFUZZ  OFF CACHE INTERNAL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE INTERNAL "" FORCE)
set(BUILD_DOC      OFF CACHE INTERNAL "" FORCE)
# Shadow a generator-expression CMAKE_INSTALL_PREFIX (injected by Flutter's
# Windows CMake) with a concrete path so libzip's pkgconfig file() calls work.
string(FIND "${CMAKE_INSTALL_PREFIX}" "$<" _prefix_genex_pos)
if(_prefix_genex_pos GREATER_EQUAL 0)
  set(CMAKE_INSTALL_PREFIX "${CMAKE_BINARY_DIR}/_install")
endif()
add_subdirectory(vendor/libzip EXCLUDE_FROM_ALL)

# libpng setup
set(PNG_SHARED OFF CACHE BOOL "Disable libpng shared library" FORCE)
set(PNG_STATIC ON CACHE BOOL "Enable libpng static library" FORCE)
set(PNG_FRAMEWORK OFF CACHE BOOL "Disable libpng framework" FORCE)
set(PNG_TESTS OFF CACHE BOOL "Disable libpng tests" FORCE)
set(PNG_TOOLS OFF CACHE BOOL "Disable libpng tools" FORCE)
set(PNG_EXECUTABLES OFF CACHE BOOL "Disable libpng executables" FORCE)
set(SKIP_INSTALL_ALL ON CACHE BOOL "Skip libpng install" FORCE)

# Point libpng to our vendored zlib
add_subdirectory(vendor/lpng1653 EXCLUDE_FROM_ALL)

if(ENGINECORE_BUILD_TESTS)
    set(BUILD_GMOCK OFF CACHE BOOL "Build GoogleMock" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "Install GoogleTest" FORCE)
    set(gtest_force_shared_crt ON CACHE BOOL "Use shared CRT for GoogleTest on MSVC" FORCE)
    add_subdirectory(vendor/googletest EXCLUDE_FROM_ALL)
endif()


# --- SOURCES SETUP ---

# ImGui
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vendor/imgui")
set(IMGUIZMO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vendor/imguizmo/src")
set(IMGUI_SOURCES
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
    ${IMGUIZMO_DIR}/ImGuizmo.cpp
)

# Only include ImGui demo in Debug builds to save space in Release
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    list(APPEND IMGUI_SOURCES ${IMGUI_DIR}/imgui_demo.cpp)
endif()

# Application sources (RECURSIVE)
file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
)

file(GLOB_RECURSE APP_HEADERS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp"
)

# Get all asset files for dependency tracking
file(GLOB_RECURSE ASSET_FILES "${ASSETS_SRC}/*")

# --- TARGET CREATION ---
if(PLATFORM_ANDROID)
    add_library(${PROJECT_NAME} SHARED
        ${APP_SOURCES}
        ${APP_HEADERS}
        ${IMGUI_SOURCES}
    )

    # Android specific resource management
    set(ANDROID_ASSETS_DST "${CMAKE_CURRENT_SOURCE_DIR}/android/app/src/main/assets")

    # Create custom target for copying Android assets
    add_custom_command(
        OUTPUT "${ANDROID_ASSETS_DST}/.timestamp"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${ANDROID_ASSETS_DST}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${ASSETS_SRC}" "${ANDROID_ASSETS_DST}"
        COMMAND ${CMAKE_COMMAND} -E touch "${ANDROID_ASSETS_DST}/.timestamp"
        DEPENDS ${ASSET_FILES}
        COMMENT "Copying assets into Android APK assets folder"
    )

    add_custom_target(copy_assets_android ALL DEPENDS "${ANDROID_ASSETS_DST}/.timestamp")
    add_dependencies(${PROJECT_NAME} copy_assets_android)
else()
    add_library(${PROJECT_NAME} SHARED
        ${APP_SOURCES}
        ${APP_HEADERS}
        ${IMGUI_SOURCES}
    )
    # Export all C symbols from the DLL so engine_api.h functions are reachable
    # by the Flutter plugin without requiring __declspec(dllexport) on each one.
    set_target_properties(${PROJECT_NAME} PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
endif()

# Copy the ffmpeg runtime DLLs next to the engine shared library so the loader
# can find them at runtime. FFMPEG_RUNTIME_DLLS is empty on non-Windows, so
# this is a no-op there.
if(FFMPEG_RUNTIME_DLLS)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${FFMPEG_RUNTIME_DLLS}
            $<TARGET_FILE_DIR:${PROJECT_NAME}>
        COMMENT "Copying ffmpeg runtime DLLs to engine output directory"
    )
endif()

# --- INCLUDE DIRECTORIES ---
target_include_directories(${PROJECT_NAME}
    PUBLIC
        include
    PRIVATE
        ${IMGUI_DIR}
        ${IMGUI_DIR}/backends
        ${IMGUIZMO_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor/glm/glm
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor/glad/include
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor/stb
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor/miniaudio
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor/json/include
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor/serializer
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor/libzip/lib
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor/lpng1653
        ${FFMPEG_INCLUDE_DIR}
)

# --- RELEASE OPTIMIZATIONS (SIZE & PERFORMANCE) ---

# Apply these options specifically to Release builds
target_compile_definitions(${PROJECT_NAME} PRIVATE
    $<$<BOOL:${PLATFORM_ANDROID}>:PLATFORM_ANDROID>
    $<$<BOOL:${PLATFORM_DESKTOP}>:PLATFORM_DESKTOP>
    # Remove ImGui debug tools and demo logic in Release
    $<$<CONFIG:Release>:IMGUI_DISABLE_DEBUG_TOOLS>
    $<$<CONFIG:Release>:IMGUI_DISABLE_DEMO_WINDOWS>
)

if(MSVC)
    # --- Windows (MSVC) Optimizations ---
    target_compile_options(${PROJECT_NAME} PRIVATE
        $<$<CONFIG:Release>:
            /Ob2    # Inline expansion (level 2)
            /Oi     # Use intrinsic functions
            /Oy     # Omit frame pointers
            /GL     # Whole program optimization
            /Gy     # Function-level linking
            /Gw     # Optimize global data
        >
    )
    target_link_options(${PROJECT_NAME} PRIVATE
        $<$<CONFIG:Release>:
            /OPT:REF    # Eliminate unreferenced functions/data
            /OPT:ICF    # Identical COMDAT folding
            /LTCG       # Link-time code generation
        >
    )
else()
    # --- Linux / Android (Clang/GCC) Optimizations ---
    target_compile_options(${PROJECT_NAME} PRIVATE
        $<$<CONFIG:Release>:
            # Use -Oz (aggressive size) for Clang, fallback to -Os for GCC
            $<$<CXX_COMPILER_ID:Clang,AppleClang>:-Oz>
            $<$<CXX_COMPILER_ID:GNU>:-Os>
            
            -fvisibility=hidden   # Hide internal symbols (Huge savings for Android .so)
            -ffunction-sections   # Place each function in its own section
            -fdata-sections       # Place each data item in its own section
        >
    )
    
    target_link_options(${PROJECT_NAME} PRIVATE
        $<$<CONFIG:Release>:
            -Wl,--gc-sections     # Garbage collect unused sections (Requires -ffunction/data-sections)
            -s                    # Strip all symbols
        >
    )
endif()

# --- LINKING ---
if(PLATFORM_ANDROID)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        GLESv3
        log
        android
        nlohmann_json::nlohmann_json
        libzip::zip
        png_static
    )
else() # Desktop
    find_package(OpenGL REQUIRED)

    add_library(glad vendor/glad/src/glad.c)
    target_include_directories(glad PUBLIC vendor/glad/include)

    target_link_libraries(${PROJECT_NAME} PRIVATE
        OpenGL::GL
        glad
        nlohmann_json::nlohmann_json
        libzip::zip
        png_static
        zlibstatic
        ${FFMPEG_IMPORT_LIBS}
    )
endif()

# --- LTO / IPO ---
if(POLICY CMP0069)
    cmake_policy(SET CMP0069 NEW)
endif()

include(CheckIPOSupported)
check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)

if(ipo_supported)
    set_target_properties(${PROJECT_NAME} PROPERTIES 
        INTERPROCEDURAL_OPTIMIZATION_RELEASE ON
    )
    message(STATUS "LTO/IPO enabled for Release builds")
else()
    message(WARNING "LTO/IPO not supported: ${ipo_error}")
endif()

if(ENGINECORE_BUILD_TESTS)
    include(CTest)
    enable_testing()
    add_subdirectory(tests)
endif()

# --- ANDROID DEPLOYMENT COMMANDS ---
if(PLATFORM_ANDROID)
    # Set output directory for the .so file
    set_target_properties(${PROJECT_NAME} PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/android/app/src/main/jniLibs/${ANDROID_ABI}"
    )
    
    # Copy the built .so to Android project after build
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory 
            "${CMAKE_CURRENT_SOURCE_DIR}/android/app/src/main/jniLibs/${ANDROID_ABI}"
        COMMAND ${CMAKE_COMMAND} -E copy 
            $<TARGET_FILE:${PROJECT_NAME}>
            "${CMAKE_CURRENT_SOURCE_DIR}/android/app/src/main/jniLibs/${ANDROID_ABI}/lib${PROJECT_NAME}.so"
        COMMENT "Copying ${PROJECT_NAME}.so to Android project"
    )
    
    
    # Find Gradle wrapper
    if(WIN32)
        set(GRADLEW "${CMAKE_CURRENT_SOURCE_DIR}/android/gradlew.bat")
    else()
        set(GRADLEW "${CMAKE_CURRENT_SOURCE_DIR}/android/gradlew")
    endif()
    
    # Determine build type for Gradle
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(GRADLE_TASK "assembleDebug")
        set(APK_NAME "app-debug.apk")
    else()
        set(GRADLE_TASK "assembleRelease")
        set(APK_NAME "app-release.apk")
    endif()
    
    # Build APK after native library is built
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${GRADLEW} ${GRADLE_TASK}
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/android"
        COMMENT "Building Android APK (${CMAKE_BUILD_TYPE})"
    )
    
    # Copy final APK to output directory
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy 
            "${CMAKE_CURRENT_SOURCE_DIR}/android/app/build/outputs/apk/$<LOWER_CASE:${CMAKE_BUILD_TYPE}>/${APK_NAME}"
            "${CMAKE_BINARY_DIR}/${PROJECT_NAME}-${CMAKE_BUILD_TYPE}.apk"
        COMMENT "Copying APK to build directory"
    )
    
    # Print success message
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E echo "========================================="
        COMMAND ${CMAKE_COMMAND} -E echo "APK built successfully!"
        COMMAND ${CMAKE_COMMAND} -E echo "Location: ${CMAKE_BINARY_DIR}/${PROJECT_NAME}-${CMAKE_BUILD_TYPE}.apk"
        COMMAND ${CMAKE_COMMAND} -E echo "========================================="
    )
endif()
