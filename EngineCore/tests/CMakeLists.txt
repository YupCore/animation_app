add_executable(engine_core_tests
    asset_uri_test.cpp
    bridge_serialization_test.cpp
    brush_stamp_packing_test.cpp
    brush_stroke_sampler_test.cpp
    compression_test.cpp
    engine_input_batch_test.cpp
    engine_project_document_test.cpp
    engine_status_test.cpp
    parameter_curve_test.cpp
    renderer_raster_layer_test.cpp
    utilities_test.cpp
    ../src/brush_engine/parameter_curve.cpp
    ../src/brush_engine/stamp_packing.cpp
    ../src/brush_engine/stroke_pipeline.cpp
    ../src/project/project_document.cpp
)

target_include_directories(engine_core_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/json/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/serializer
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glm/glm
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glad/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/zlib
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/lpng1653
        ${CMAKE_BINARY_DIR}/vendor/lpng1653
)

target_link_libraries(engine_core_tests
    PRIVATE
        GTest::gtest_main
        zlibstatic
)

include(GoogleTest)
gtest_discover_tests(engine_core_tests)

if(WIN32)
    add_executable(engine_gl_tests
        gl_integration_test.cpp
        wgl_test_context.cpp
        gl_error_stub.cpp
        ../src/rendering/gl/gl_resource.cpp
        ../src/rendering/gl/texture.cpp
        ../src/rendering/gl/framebuffer.cpp
        ../src/rendering/gl/shader.cpp
        ../src/rendering/raster_paint_targets.cpp
    )

    target_include_directories(engine_gl_tests
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/../include
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glad/include
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glm/glm
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/stb
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/miniaudio
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/json/include
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/libzip/lib
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/lpng1653
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/imgui
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/imgui/backends
            ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/imguizmo
    )

    target_link_libraries(engine_gl_tests
        PRIVATE
            GTest::gtest_main
            glad
            opengl32
    )

    gtest_discover_tests(engine_gl_tests)
endif()
