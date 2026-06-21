if(NOT WIN32)
    message(STATUS "EngineCore benchmarks are Windows-only for now")
    return()
endif()

add_executable(animation_app_test_bench
    animation_app_test_bench.cpp
)

add_executable(frame_cache_bench
    frame_cache_bench.cpp
)

target_include_directories(animation_app_test_bench
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glad/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glm/glm
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/json/include
)

target_include_directories(frame_cache_bench
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glad/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/glm/glm
        ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/json/include
)

target_link_libraries(animation_app_test_bench
    PRIVATE
        AnimationAPP
        glad
)

target_link_libraries(frame_cache_bench
    PRIVATE
        AnimationAPP
        glad
)

add_custom_command(TARGET animation_app_test_bench POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:AnimationAPP>
        $<TARGET_FILE_DIR:animation_app_test_bench>
    COMMENT "Copying AnimationAPP runtime next to benchmark executable"
)

add_custom_command(TARGET frame_cache_bench POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:AnimationAPP>
        $<TARGET_FILE_DIR:frame_cache_bench>
    COMMENT "Copying AnimationAPP runtime next to frame cache benchmark executable"
)

copy_ffmpeg_runtime_dlls(animation_app_test_bench)
copy_ffmpeg_runtime_dlls(frame_cache_bench)
