cmake_minimum_required(VERSION 3.20)

project(MyCppContainer LANGUAGES CXX)

add_library(mycppcontainer INTERFACE)

target_include_directories(mycppcontainer INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(mycppcontainer INTERFACE cxx_std_20)

add_subdirectory(examples)

include(CTest)

if(BUILD_TESTING)
    find_package(Catch2 3 REQUIRED)
    add_subdirectory(tests)
endif()

option(
    MYCPPCONTAINER_ENABLE_SANITIZERS
    "Enable ASan and UBSan for tests"
    OFF
)

option(MYCPPCONTAINER_ENABLE_BENCHMARKS "Build the container benchmark suite" OFF)
option(MYCPPCONTAINER_ENABLE_ALLOCATOR_BENCHMARKS "Build the allocator benchmark suite" OFF)
if(MYCPPCONTAINER_ENABLE_BENCHMARKS)
    # Some installed LLVM packages probe C dependencies in LLVMConfig.cmake.
    enable_language(C)
endif()
if(MYCPPCONTAINER_ENABLE_BENCHMARKS OR MYCPPCONTAINER_ENABLE_ALLOCATOR_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()
