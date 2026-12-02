#=======================================================================================================================
#----[GOOGLETEST]-----------------------------------------------------------------------------------------[GOOGLETEST]
#=======================================================================================================================
include(FetchContent)

FetchContent_Declare(googletest
        URL      https://github.com/google/googletest/releases/download/v1.17.0/googletest-1.17.0.tar.gz
        URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)

set(BUILD_GMOCK   OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# GoogleTest must use the same standard library as edera
edera_use_libcxx(gtest      PRIVATE)
edera_use_libcxx(gtest_main PRIVATE)

include(GoogleTest)



#=======================================================================================================================
#----[TEST MODULES]-------------------------------------------------------------------------------------[TEST MODULES]
#=======================================================================================================================
# one executable per module: edera_tests_<module>
function(edera_add_test_module module)
    set(target edera_tests_${module})
    add_executable(${target} ${ARGN})
    target_link_libraries(${target} PRIVATE edera::edera GTest::gtest_main)
    target_compile_options(${target} PRIVATE -Wall -Wextra)
    gtest_discover_tests(${target})
endfunction()

edera_add_test_module(memory
        memory/memory_test.cpp
        memory/hash_utils_test.cpp
        memory/base_iterator_test.cpp
        memory/memory_debug_test.cpp
        )

edera_add_test_module(allocators
        allocators/linear_allocator_test.cpp
        allocators/queue_allocator_test.cpp
        allocators/blocks_allocator_test.cpp
        allocators/hooks_allocator_test.cpp
        allocators/allocators_threads_test.cpp
        allocators/pool_allocator_test.cpp
        )

edera_add_test_module(array
        array/dyn_array_test.cpp
        array/fix_array_test.cpp
        array/sub_array_test.cpp
        array/hooks_array_test.cpp
        array/kns_array_test.cpp
        array/bit_array_test.cpp
        )

edera_add_test_module(pool
        pool/object_pool_test.cpp
        )

edera_add_test_module(stack
        stack/stack_test.cpp
        )

edera_add_test_module(queue
        queue/queue_test.cpp
        )

edera_add_test_module(hash_table
        hash_table/hash_table_test.cpp
        )

edera_add_test_module(strings
        strings/strings_test.cpp
        )

edera_add_test_module(ecs
        ecs/ecs_test.cpp
        ecs/blocks_ecs_test.cpp
        )
