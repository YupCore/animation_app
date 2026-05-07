add_executable(engine_core_tests
    asset_uri_test.cpp
    compression_test.cpp
    parameter_curve_test.cpp
    ../src/brush_engine/parameter_curve.cpp
)

target_include_directories(engine_core_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/json/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/zlib
)

target_link_libraries(engine_core_tests
    PRIVATE
        GTest::gtest_main
        zlibstatic
)

include(GoogleTest)
gtest_discover_tests(engine_core_tests)
