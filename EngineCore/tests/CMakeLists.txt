set(IMGUIZMO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../vendor/imguizmo/src")

file(GLOB_RECURSE ALL_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
)

set(CORE_SUPPORT_SOURCES
    ../src/audio/audio_mixer.cpp
    ../src/audio/audio_preview_player.cpp
    ../src/audio/audio_source_cache.cpp
    ../src/audio/miniaudio_impl.cpp
    ../src/assets/asset_resolver.cpp
    ../src/io/media/codec_capability_probe.cpp
    ../src/io/media/hardware_capability_cache.cpp
    ../src/io/media/media_decode_session.cpp
    ../src/io/media/ffmpeg_memory_format.cpp
    ../src/io/media/image_sequence_source.cpp
    ../src/io/media/media_importer.cpp
    ../src/io/media/media_probe.cpp
    ../src/io/project/project_io.cpp
    ../src/brush_engine/parameter_curve.cpp
    ../src/brush_engine/brush_preset_store.cpp
    ../src/brush_engine/stamp_packing.cpp
    ../src/brush_engine/stroke_pipeline.cpp
    ../src/project/project_document.cpp
    ../src/gpu/framebuffer.cpp
    ../src/gpu/fullscreen_triangle.cpp
    ../src/gpu/dxgi_factory.cpp
    ../src/gpu/gl_helpers.cpp
    ../src/gpu/readback_pbo_ring.cpp
    ../src/gpu/shader.cpp
    ../src/gpu/texture.cpp
    ../src/rendering/media/media_frame_upload_cache.cpp
    ../src/rendering/media/media_decode_worker.cpp
    ../src/rendering/media/media_source_resolver.cpp
    ../src/rendering/media/nv12_to_rgba_pass.cpp
    ../src/rendering/media/rgba_to_linear_pass.cpp
    ../src/rendering/visual_transform.cpp
    ../src/rendering/render_debug.cpp
    ../src/rendering/overlays/overlay_planner.cpp
    ../src/rendering/presentation/readback_buffer.cpp
    ../src/rendering/viewport_camera_controller.cpp
    ../src/rendering/viewport_camera_math.cpp
)

set(CORE_TEST_SOURCES ${ALL_TEST_SOURCES})
list(FILTER CORE_TEST_SOURCES EXCLUDE REGEX "(animated_brush_tip_loader_test|composition_renderer_gl_test|engine_command_test|engine_export_api_test|effect_pass_test|frame_cache_test|gl_integration_test|gl_resource_lifecycle_test|gl_state_test|image_import_test|media_export_integration_test|media_export_session_test|raster_layer_runtime_test|readback_pbo_ring_test|tiled_raster_runtime_test|wgl_test_context)\\.cpp$")
list(FILTER CORE_TEST_SOURCES EXCLUDE REGEX "engine_audio_api_test\\.cpp$")
list(FILTER CORE_TEST_SOURCES EXCLUDE REGEX "(raster_layer_source_resolver_test|composition_layer_source_resolver_test|tiled_layer_assembler_test)\\.cpp$")
list(FILTER CORE_TEST_SOURCES EXCLUDE REGEX "(media_source_resolver_gl_test|media_layer_renderer_gl_test|media_source_sampling_gl_test)\\.cpp$")
list(FILTER CORE_TEST_SOURCES EXCLUDE REGEX "test_compat_gl\\.cpp$")

add_executable(engine_core_tests
    ${CORE_TEST_SOURCES}
    ${CORE_SUPPORT_SOURCES}
)
copy_ffmpeg_runtime_dlls(engine_core_tests)

target_include_directories(engine_core_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/json/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/serializer
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glm/glm
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glad/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/miniaudio
        ${FFMPEG_INCLUDE_DIR}
)
target_compile_definitions(engine_core_tests PRIVATE ANIMATIONAPP_AUDIO_TESTING=1)

target_link_libraries(engine_core_tests
    PRIVATE
        GTest::gtest_main
        glad
        ${FFMPEG_IMPORT_LIBS}
)

if(WIN32)
    target_link_libraries(engine_core_tests PRIVATE opengl32 dxgi d3d11)
endif()

include(GoogleTest)
gtest_discover_tests(engine_core_tests)

if(WIN32)
    file(GLOB_RECURSE GL_SUPPORT_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/../src/*.cpp"
    )
    set(GL_TEST_SOURCES ${ALL_TEST_SOURCES})
    list(FILTER GL_TEST_SOURCES EXCLUDE REGEX "gl_error_stub\\.cpp$")

    add_executable(engine_gl_tests
        ${GL_TEST_SOURCES}
        ${GL_SUPPORT_SOURCES}
        ../vendor/imgui/imgui.cpp
        ../vendor/imgui/imgui_draw.cpp
        ../vendor/imgui/imgui_tables.cpp
        ../vendor/imgui/imgui_widgets.cpp
        ../vendor/imgui/backends/imgui_impl_opengl3.cpp
        ${IMGUIZMO_DIR}/ImGuizmo.cpp
    )
    copy_ffmpeg_runtime_dlls(engine_gl_tests)

    target_include_directories(engine_gl_tests
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/../include
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glad/include
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glm/glm
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/miniaudio
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/json/include
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/serializer
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/imgui
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/imgui/backends
            ${IMGUIZMO_DIR}
            ${FFMPEG_INCLUDE_DIR}
    )
    target_compile_definitions(engine_gl_tests PRIVATE ANIMATIONAPP_AUDIO_TESTING=1)

    target_link_libraries(engine_gl_tests
        PRIVATE
            GTest::gtest_main
            glad
            opengl32
            ${FFMPEG_IMPORT_LIBS}
    )

    gtest_discover_tests(engine_gl_tests)
endif()
