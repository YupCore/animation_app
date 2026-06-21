set(IMGUIZMO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../vendor/imguizmo/src")

file(GLOB_RECURSE ALL_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
)

file(GLOB_RECURSE ENGINE_TEST_SUPPORT_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/*.cpp"
)
file(GLOB ENGINE_CORE_ASSET_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/assets/*.cpp"
)
file(GLOB ENGINE_CORE_AUDIO_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/audio/*.cpp"
)
set(ENGINE_CORE_SUPPORT_SOURCES
    ${ENGINE_CORE_ASSET_SOURCES}
    ${ENGINE_CORE_AUDIO_SOURCES}
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/io/media/animated_brush_tip_loader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/io/media/codec_capability_probe.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/io/media/ffmpeg_memory_format.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/io/media/hardware_capability_cache.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/io/media/image_sequence_source.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/io/media/media_decode_session.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/io/media/media_importer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/io/media/media_probe.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/io/project/raster_payload_runtime_bridge.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/io/project/raster_payload_store.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/common/utilities.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/common/lz4_compression.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/common/rgba8_shuffle.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/brush_engine/brush_preset_store.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/brush_engine/parameter_curve.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/brush_engine/stamp_extents.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/brush_engine/stamp_packing.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/brush_engine/stroke_pipeline.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/rendering/raster/bucket_fill.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/engine/engine_api_validation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/engine/media_batch_abi.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/gpu/dxgi_factory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/project/effect_package.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/project/effect_package_index.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/project/effect_package_loader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/project/project_document.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/rendering/media/media_decode_worker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/rendering/overlays/overlay_planner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/rendering/presentation/readback_buffer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/rendering/viewport_camera_controller.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/rendering/viewport_camera_math.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/rendering/visual_transform.cpp
)

set(RGBA8_SHUFFLE_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/../src/common/rgba8_shuffle.cpp")
if(MSVC AND EXISTS "${RGBA8_SHUFFLE_SOURCE}")
    set_source_files_properties("${RGBA8_SHUFFLE_SOURCE}" PROPERTIES
        COMPILE_DEFINITIONS ANIMATIONAPP_RGBA8_SHUFFLE_ENABLE_MSVC_AVX2
        COMPILE_OPTIONS /arch:AVX2
    )
endif()

set(COMMON_TEST_HELPER_SOURCES
    test_image_write.cpp
)

set(RENDER_CONTRACT_TEST_REGEX
    "(composition_layer_source_resolver_test|composition_renderer_gl_test|effect_executor_test|effect_result_store_test|engine_audio_api_test|engine_command_test|engine_export_api_test|frame_cache_test|gl_integration_test|media_export_integration_test|media_export_session_test|media_layer_renderer_gl_test|media_source_resolver_gl_test|media_source_resolver_test|media_source_sampling_gl_test|project_io_test|raster_layer_source_resolver_test|tiled_layer_assembler_test)\\.cpp$")
set(LOW_LEVEL_GL_TEST_REGEX
    "(effect_shader_compiler_test|gl_resource_lifecycle_test|gl_state_test|media_frame_upload_contract_test|pass_state_contract_test|raster_layer_runtime_gl_test|raster_layer_runtime_test|readback_pbo_ring_test)\\.cpp$")

set(CORE_TEST_SOURCES ${ALL_TEST_SOURCES})
list(FILTER CORE_TEST_SOURCES EXCLUDE REGEX "${RENDER_CONTRACT_TEST_REGEX}")
list(FILTER CORE_TEST_SOURCES EXCLUDE REGEX "${LOW_LEVEL_GL_TEST_REGEX}")
list(FILTER CORE_TEST_SOURCES EXCLUDE REGEX "gl_error_stub\\.cpp$")

add_executable(engine_core_tests
    ${CORE_TEST_SOURCES}
    ${COMMON_TEST_HELPER_SOURCES}
    render_debug_stub.cpp
    ${ENGINE_CORE_SUPPORT_SOURCES}
)
copy_ffmpeg_runtime_dlls(engine_core_tests)

target_include_directories(engine_core_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/json/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/serializer
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/lz4/lib
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glm/glm
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glad/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/miniaudio
        ${FFMPEG_INCLUDE_DIR}
)
target_compile_definitions(engine_core_tests PRIVATE ANIMATIONAPP_AUDIO_TESTING=1)

target_link_libraries(engine_core_tests
    PRIVATE
        GTest::gtest_main
        lz4_vendor
        ${FFMPEG_IMPORT_LIBS}
)

if(WIN32)
    target_link_libraries(engine_core_tests PRIVATE dxgi d3d11)
endif()

include(GoogleTest)
gtest_discover_tests(engine_core_tests TEST_PREFIX "core::")

if(WIN32)
    set(RENDER_CONTRACT_TEST_SOURCES ${ALL_TEST_SOURCES})
    list(FILTER RENDER_CONTRACT_TEST_SOURCES INCLUDE REGEX "${RENDER_CONTRACT_TEST_REGEX}")

    add_executable(engine_render_contract_tests
        ${RENDER_CONTRACT_TEST_SOURCES}
        ${COMMON_TEST_HELPER_SOURCES}
        ${ENGINE_TEST_SUPPORT_SOURCES}
        ../vendor/imgui/imgui.cpp
        ../vendor/imgui/imgui_draw.cpp
        ../vendor/imgui/imgui_tables.cpp
        ../vendor/imgui/imgui_widgets.cpp
        ../vendor/imgui/backends/imgui_impl_opengl3.cpp
        ${IMGUIZMO_DIR}/ImGuizmo.cpp
    )
    copy_ffmpeg_runtime_dlls(engine_render_contract_tests)

    target_include_directories(engine_render_contract_tests
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/../include
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glad/include
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glm/glm
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/miniaudio
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/json/include
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/serializer
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/lz4/lib
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/imgui
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/imgui/backends
            ${IMGUIZMO_DIR}
            ${FFMPEG_INCLUDE_DIR}
    )
    target_compile_definitions(engine_render_contract_tests PRIVATE ANIMATIONAPP_AUDIO_TESTING=1)

    target_link_libraries(engine_render_contract_tests
        PRIVATE
            GTest::gtest_main
            glad
            opengl32
            lz4_vendor
            ${FFMPEG_IMPORT_LIBS}
    )
    if(OpenMP_CXX_FOUND)
        target_link_libraries(engine_render_contract_tests PRIVATE OpenMP::OpenMP_CXX)
    endif()

    gtest_discover_tests(engine_render_contract_tests TEST_PREFIX "render_contract::")

    set(LOW_LEVEL_GL_TEST_SOURCES ${ALL_TEST_SOURCES})
    list(FILTER LOW_LEVEL_GL_TEST_SOURCES INCLUDE REGEX "${LOW_LEVEL_GL_TEST_REGEX}")

    add_executable(engine_gl_low_level_tests
        ${LOW_LEVEL_GL_TEST_SOURCES}
        ${ENGINE_TEST_SUPPORT_SOURCES}
        ../vendor/imgui/imgui.cpp
        ../vendor/imgui/imgui_draw.cpp
        ../vendor/imgui/imgui_tables.cpp
        ../vendor/imgui/imgui_widgets.cpp
        ../vendor/imgui/backends/imgui_impl_opengl3.cpp
        ${IMGUIZMO_DIR}/ImGuizmo.cpp
    )
    copy_ffmpeg_runtime_dlls(engine_gl_low_level_tests)

    target_include_directories(engine_gl_low_level_tests
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/../include
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glad/include
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glm/glm
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/miniaudio
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/json/include
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/serializer
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/lz4/lib
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/imgui
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/imgui/backends
            ${IMGUIZMO_DIR}
            ${FFMPEG_INCLUDE_DIR}
    )
    target_compile_definitions(engine_gl_low_level_tests PRIVATE ANIMATIONAPP_AUDIO_TESTING=1)

    target_link_libraries(engine_gl_low_level_tests
        PRIVATE
            GTest::gtest_main
            glad
            opengl32
            lz4_vendor
            ${FFMPEG_IMPORT_LIBS}
    )
    if(OpenMP_CXX_FOUND)
        target_link_libraries(engine_gl_low_level_tests PRIVATE OpenMP::OpenMP_CXX)
    endif()

    gtest_discover_tests(engine_gl_low_level_tests TEST_PREFIX "gl_low_level::")
endif()
