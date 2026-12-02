cmake_minimum_required(VERSION 3.21)
project(edera LANGUAGES CXX)

#=======================================================================================================================
#----[OPTIONS]-----------------------------------------------------------------------------------------------[OPTIONS]
#=======================================================================================================================
# tests and examples are built only when edera is the top-level project
option(EDERA_BUILD_TESTS    "Build edera unit tests (downloads GoogleTest)" ${PROJECT_IS_TOP_LEVEL})
option(EDERA_BUILD_EXAMPLES "Build edera examples"                          ${PROJECT_IS_TOP_LEVEL})
option(EDERA_BUILD_BENCHMARKS "Build edera benchmarks (downloads Google Benchmark)" OFF)
option(EDERA_USE_LIBCXX     "Use LLVM libc++ as the C++ standard library"   ON)
option(EDERA_SANITIZERS     "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(EDERA_SANITIZE_THREAD "Build with ThreadSanitizer (data races)"                  OFF)

if (EDERA_SANITIZERS AND EDERA_SANITIZE_THREAD)
    message(FATAL_ERROR "EDERA_SANITIZERS and EDERA_SANITIZE_THREAD cannot be used together (ASan and TSan are incompatible)")
endif ()



#=======================================================================================================================
#----[COMPILER]---------------------------------------------------------------------------------------------[COMPILER]
#=======================================================================================================================
# edera requires Clang (Clang, AppleClang, Emscripten): the code uses Clang-only attributes (diagnose_if)
if (NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "edera requires Clang, found: ${CMAKE_CXX_COMPILER_ID}")
endif ()

# clang-cl (MSVC compatible driver) uses the Microsoft STL: on Windows use llvm-mingw instead
if (MSVC OR CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    message(FATAL_ERROR "edera does not support clang-cl/MSVC: on Windows use the llvm-mingw toolchain (clang + libc++)")
endif ()

message(STATUS "edera: compiler ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")



#----libc++
# libc++ is already the default on macOS, llvm-mingw and Emscripten: only Linux needs the flag
set(EDERA_LIBCXX_FLAGS "")
if (EDERA_USE_LIBCXX AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(EDERA_LIBCXX_FLAGS "-stdlib=libc++")
endif ()

# applies the standard library flags to a target (used also for GoogleTest)
function(edera_use_libcxx target scope)
    if (EDERA_LIBCXX_FLAGS)
        target_compile_options(${target} ${scope} ${EDERA_LIBCXX_FLAGS})
        target_link_options   (${target} ${scope} ${EDERA_LIBCXX_FLAGS})
    endif ()
endfunction()



#=======================================================================================================================
#----[SOURCES]-----------------------------------------------------------------------------------------------[SOURCES]
#=======================================================================================================================
set(EDERA_SOURCES
        #----memory
        edera/memory/memory.h
        edera/memory/memory_debug.h
        edera/memory/memory_debug.cpp
        edera/memory/base_iterator.h
        edera/memory/hash_utils.h
        edera/memory/type_id.h

        #----allocators
        edera/allocators/linear_allocator.h
        edera/allocators/linear_allocator.cpp
        edera/allocators/queue_allocator.h
        edera/allocators/queue_allocator.cpp
        edera/allocators/blocks_allocator.h
        edera/allocators/blocks_allocator.cpp
        edera/allocators/hooks_allocator.h
        edera/allocators/pool_allocator.h

        #----array
        edera/array/bit_array.h
        edera/array/dyn_array.h
        edera/array/fix_array.h
        edera/array/sub_array.h
        edera/array/hooks_array.h
        edera/array/kns_array.h

        #----pool
        edera/pool/object_pool.h

        #----stack
        edera/stack/dyn_stack.h
        edera/stack/fix_stack.h

        #----queue
        edera/queue/dyn_queue.h
        edera/queue/fix_queue.h

        #----hash table
        edera/hash_table/dyn_hstable.h
        edera/hash_table/fix_hstable.h
        edera/hash_table/sub_hstable.h
        edera/hash_table/hooks_hstable.h
        edera/hash_table/hstable_core.h

        #----strings
        edera/strings/string_utils.h
        edera/strings/kns_string.h
        edera/strings/fix_string.h
        edera/strings/dyn_string.h

        #----ecs
        edera/ecs/ecs.h
        edera/ecs/entities.h
        edera/ecs/components.h
        edera/ecs/blocks_ecs.h
        )#EDERA_SOURCES



#=======================================================================================================================
#----[LIBRARY]-----------------------------------------------------------------------------------------------[LIBRARY]
#=======================================================================================================================
add_library(edera STATIC ${EDERA_SOURCES})
add_library(edera::edera ALIAS edera)

target_compile_features(edera PUBLIC cxx_std_17)

# headers are included from the project root: #include "edera/array/dyn_array.h"
target_include_directories(edera PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>)

# debug checks live in the headers: consumers must see the same value
target_compile_definitions(edera PUBLIC
        $<$<CONFIG:Debug>:EDERA_DEBUG=1>)

edera_use_libcxx(edera PUBLIC)

# blocks_allocator and hooks_allocator use std::mutex
# (Emscripten: threads need -pthread; without it std::mutex compiles and does nothing)
if (NOT EMSCRIPTEN)
    find_package(Threads REQUIRED)
    target_link_libraries(edera PUBLIC Threads::Threads)
endif ()

# on the web the download size matters: smallest code in Release
if (EMSCRIPTEN)
    target_compile_options(edera PRIVATE $<$<CONFIG:Release>:-Oz>)
endif ()

# ASan + UBSan (LLVM compiler-rt): PUBLIC, every executable linking edera gets the runtime
# -fno-sanitize-recover: an undefined behavior aborts the program, so the test fails
if (EDERA_SANITIZERS)
    set(EDERA_SANITIZER_FLAGS -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
    target_compile_options(edera PUBLIC ${EDERA_SANITIZER_FLAGS})
    target_link_options   (edera PUBLIC ${EDERA_SANITIZER_FLAGS})
    message(STATUS "edera: sanitizers ON (address, undefined)")
endif ()

# TSan (LLVM compiler-rt): finds data races between threads
if (EDERA_SANITIZE_THREAD)
    set(EDERA_TSAN_FLAGS -fsanitize=thread -fno-omit-frame-pointer)
    target_compile_options(edera PUBLIC ${EDERA_TSAN_FLAGS})
    target_link_options   (edera PUBLIC ${EDERA_TSAN_FLAGS})
    message(STATUS "edera: sanitizers ON (thread)")
endif ()



#=======================================================================================================================
#----[TESTS & EXAMPLES & BENCHMARKS]-----------------------------------------------------[TESTS & EXAMPLES & BENCHMARKS]
#=======================================================================================================================
if (EDERA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif ()

if (EDERA_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif ()

if (EDERA_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif ()
