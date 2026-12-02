//
// edera - benchmarks for edera/memory
//

#include <benchmark/benchmark.h>

#include <cstdlib>
#include <string>

#include "edera/memory/memory.h"
#include "edera/memory/hash_utils.h"

using edera::mem;
using edera::hash_utils;



//=======================
//----ALLOCATION
//=======================
//baseline: the system allocator
static void bm_malloc_free(benchmark::State &state)
{
    const size_t size = size_t(state.range(0));
    for (auto _ : state) {
        void *_ptr = std::malloc(size);
        benchmark::DoNotOptimize(_ptr);
        std::free(_ptr);
    }//-
}//()
BENCHMARK(bm_malloc_free)->Arg(64)->Arg(4096);

static void bm_allocate_align(benchmark::State &state)
{
    const size_t size = size_t(state.range(0));
    for (auto _ : state) {
        void *_ptr = mem::allocate_align(size, EDERA_CACHE_LINE_SIZE);
        benchmark::DoNotOptimize(_ptr);
        mem::deallocate_align(_ptr);
    }//-
}//()
BENCHMARK(bm_allocate_align)->Arg(64)->Arg(4096);



//=======================
//----HASH
//=======================
static void bm_hash_sdbm(benchmark::State &state)
{
    const std::string key(size_t(state.range(0)), 'k');
    for (auto _ : state)
        benchmark::DoNotOptimize(hash_utils::hash_sdbm(key.c_str()));
    state.SetBytesProcessed(int64_t(state.iterations()) * state.range(0));
}//()
BENCHMARK(bm_hash_sdbm)->Arg(8)->Arg(64)->Arg(1024);

static void bm_offset_to_prime_num(benchmark::State &state)
{
    uint32_t value = uint32_t(state.range(0));
    for (auto _ : state) {
        benchmark::DoNotOptimize(value);
        benchmark::DoNotOptimize(hash_utils::offset_to_prime_num(value));
    }//-
}//()
BENCHMARK(bm_offset_to_prime_num)->Arg(1000)->Arg(1000000);
