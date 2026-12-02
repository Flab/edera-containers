#=======================================================================================================================
#----[GOOGLE BENCHMARK]---------------------------------------------------------------------------------[GOOGLE BENCHMARK]
#=======================================================================================================================
include(FetchContent)

FetchContent_Declare(benchmark
        URL      https://github.com/google/benchmark/archive/refs/tags/v1.10.0.tar.gz
        URL_HASH SHA256=acc5c7c0fbed855c4aaa2d7c3c36fb82b0c15c28f4e151e3f679c2fc0aa404af
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)

set(BENCHMARK_ENABLE_TESTING      OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_GTEST_TESTS  OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_INSTALL      OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_WERROR       OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(benchmark)

# Google Benchmark must use the same standard library as edera
edera_use_libcxx(benchmark      PRIVATE)
edera_use_libcxx(benchmark_main PRIVATE)

# numbers are meaningful only with optimizations
if (NOT CMAKE_BUILD_TYPE STREQUAL "Release")
    message(WARNING "edera: benchmarks built without CMAKE_BUILD_TYPE=Release, timings are not meaningful")
endif ()



#=======================================================================================================================
#----[BENCHMARK MODULES]-------------------------------------------------------------------------------[BENCHMARK MODULES]
#=======================================================================================================================
# one executable per module: edera_bench_<module>
function(edera_add_bench_module module)
    set(target edera_bench_${module})
    add_executable(${target} ${ARGN})
    target_link_libraries(${target} PRIVATE edera::edera benchmark::benchmark_main)
endfunction()

edera_add_bench_module(memory
        memory/memory_bench.cpp
        )

edera_add_bench_module(allocators
        allocators/allocators_bench.cpp
        )

edera_add_bench_module(array
        array/dyn_array_bench.cpp
        array/fix_array_bench.cpp
        array/sub_array_bench.cpp
        array/hooks_array_bench.cpp
        array/kns_array_bench.cpp
        array/bit_array_bench.cpp
        )

edera_add_bench_module(queue
        queue/queue_bench.cpp
        )

edera_add_bench_module(hash_table
        hash_table/hstable_bench.cpp
        )

edera_add_bench_module(strings
        strings/strings_bench.cpp
        )

edera_add_bench_module(pool
        pool/object_pool_bench.cpp
        )
