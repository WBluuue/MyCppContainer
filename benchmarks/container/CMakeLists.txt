find_package(LLVM CONFIG REQUIRED)
add_executable(container_lab_benchmarks
    main.cpp
    bench_append.cpp
    bench_transfer.cpp
    bench_read.cpp
    diagnostics.cpp
    assembly_probe.cpp
)
target_include_directories(container_lab_benchmarks PRIVATE support)
target_include_directories(container_lab_benchmarks SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS})
target_link_libraries(container_lab_benchmarks PRIVATE mycppcontainer benchmark::benchmark)
if(TARGET LLVM)
    target_link_libraries(container_lab_benchmarks PRIVATE LLVM)
else()
    llvm_map_components_to_libnames(llvm_bench_libraries Support)
    target_link_libraries(container_lab_benchmarks PRIVATE ${llvm_bench_libraries})
endif()
target_compile_definitions(container_lab_benchmarks PRIVATE
    LAB_BENCHMARK_VERSION="${benchmark_VERSION}"
    LAB_LLVM_VERSION="${LLVM_PACKAGE_VERSION}"
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(container_lab_benchmarks PRIVATE -Wall -Wextra -Wpedantic)
    if(MYCPPCONTAINER_BENCHMARK_SANITIZERS)
        target_compile_options(container_lab_benchmarks PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(container_lab_benchmarks PRIVATE -fsanitize=address,undefined)
    endif()
endif()
