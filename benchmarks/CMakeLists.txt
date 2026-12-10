find_package(benchmark 1.9 CONFIG QUIET)
if(NOT benchmark_FOUND)
    option(MYCPPCONTAINER_FETCH_BENCHMARK "Fetch the pinned Google Benchmark release" OFF)
    if(NOT MYCPPCONTAINER_FETCH_BENCHMARK)
        message(FATAL_ERROR "Google Benchmark >= 1.9 is required. Set benchmark_DIR or enable MYCPPCONTAINER_FETCH_BENCHMARK.")
    endif()
    include(FetchContent)
    set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "Build Google Benchmark tests")
    set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "Install Google Benchmark")
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    set(MYCPPCONTAINER_BENCHMARK_ARCHIVE "" CACHE FILEPATH "Local copy of the pinned Google Benchmark archive")
    set(benchmark_archive https://codeload.github.com/google/benchmark/tar.gz/refs/tags/v1.9.4)
    if(MYCPPCONTAINER_BENCHMARK_ARCHIVE)
        set(benchmark_archive "${MYCPPCONTAINER_BENCHMARK_ARCHIVE}")
    endif()
    FetchContent_Declare(googlebenchmark
        URL "${benchmark_archive}"
        URL_HASH SHA256=b334658edd35efcf06a99d9be21e4e93e092bd5f95074c1673d5c8705d95c104
    )
    FetchContent_MakeAvailable(googlebenchmark)
    set(benchmark_VERSION 1.9.4)
endif()

option(MYCPPCONTAINER_BENCHMARK_SANITIZERS "Instrument benchmark fixtures for smoke checks" OFF)
if(MYCPPCONTAINER_ENABLE_BENCHMARKS)
    find_package(LLVM CONFIG REQUIRED)
    add_executable(container_lab_benchmarks
        main.cpp
        bench_append.cpp
        bench_transfer.cpp
        bench_read.cpp
        diagnostics.cpp
        assembly_probe.cpp
    )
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
endif()

if(MYCPPCONTAINER_ENABLE_ALLOCATOR_BENCHMARKS)
    add_subdirectory(allocator)
endif()
