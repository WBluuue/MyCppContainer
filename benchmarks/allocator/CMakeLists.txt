add_executable(allocator_benchmarks
    fixed_object.cpp
    chunks.cpp
    arena.cpp
    pretouch.cpp
)
target_link_libraries(allocator_benchmarks PRIVATE mycppcontainer benchmark::benchmark_main)

add_executable(allocator_diagnostics diagnostics.cpp)
target_link_libraries(allocator_diagnostics PRIVATE mycppcontainer benchmark::benchmark)

foreach(allocator_target IN ITEMS allocator_benchmarks allocator_diagnostics)
    target_compile_definitions(${allocator_target} PRIVATE LAB_BENCHMARK_VERSION="${benchmark_VERSION}")
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${allocator_target} PRIVATE -Wall -Wextra -Wpedantic)
        if(MYCPPCONTAINER_BENCHMARK_SANITIZERS)
            target_compile_options(${allocator_target} PRIVATE
                -fsanitize=address,undefined -fno-omit-frame-pointer)
            target_link_options(${allocator_target} PRIVATE -fsanitize=address,undefined)
        endif()
    endif()
endforeach()
