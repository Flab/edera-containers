//
// edera - benchmarks for edera/allocators
//

#include <benchmark/benchmark.h>

#include "edera/allocators/linear_allocator.h"
#include "edera/allocators/queue_allocator.h"
#include "edera/allocators/blocks_allocator.h"
#include "edera/allocators/hooks_allocator.h"

using edera::linear_allocator;
using edera::queue_allocator;
using edera::blocks_allocator;
using edera::hooks_allocator;



namespace {
    constexpr size_t buffer_size = 1 << 20;   //1 MiB: refilled rarely, the refill cost is negligible
}



//=======================
//----LINEAR ALLOCATOR
//=======================
//hot path of dyn_array / dyn_stack push
static void bm_linear_allocate(benchmark::State &state)
{
    linear_allocator a;
    a.reserve(buffer_size, EDERA_CACHE_LINE_SIZE);
    for (auto _ : state) {
        if (a.full())
            a.clear();
        benchmark::DoNotOptimize(a.allocate(sizeof(int)));
    }//-
}//()
BENCHMARK(bm_linear_allocate);

//push + pop
static void bm_linear_allocate_deallocate(benchmark::State &state)
{
    linear_allocator a;
    a.reserve(buffer_size, EDERA_CACHE_LINE_SIZE);
    for (auto _ : state) {
        benchmark::DoNotOptimize(a.allocate(sizeof(int)));
        a.deallocate(sizeof(int));
    }//-
}//()
BENCHMARK(bm_linear_allocate_deallocate);

//growth: copies the used bytes into a bigger buffer
static void bm_linear_expand(benchmark::State &state)
{
    const size_t used = size_t(state.range(0));
    for (auto _ : state) {
        state.PauseTiming();
        linear_allocator a;
        a.reserve(used, EDERA_CACHE_LINE_SIZE);
        a.allocate(used);
        state.ResumeTiming();
        a.expand(used, EDERA_CACHE_LINE_SIZE);
        benchmark::DoNotOptimize(a.data());
    }//-
    state.SetBytesProcessed(int64_t(state.iterations()) * state.range(0));
}//()
BENCHMARK(bm_linear_expand)->Arg(1 << 10)->Arg(1 << 16)->Arg(1 << 20);



//=======================
//----QUEUE ALLOCATOR
//=======================
//hot path of dyn_queue push + pop
static void bm_queue_allocate_deallocate(benchmark::State &state)
{
    queue_allocator q;
    q.reserve(buffer_size, EDERA_CACHE_LINE_SIZE);
    for (auto _ : state) {
        benchmark::DoNotOptimize(q.allocate(sizeof(int)));
        q.deallocate(sizeof(int));
    }//-
}//()
BENCHMARK(bm_queue_allocate_deallocate);



//=======================
//----BLOCKS ALLOCATOR
//=======================
//locked: one mutex per block
static void bm_blocks_allocate_block(benchmark::State &state)
{
    constexpr size_t numof_blocks = buffer_size / 64;   //local counter: offset()/capacity() would add two more locks
    blocks_allocator b;
    b.reserve(buffer_size);
    size_t allocated = 0;
    for (auto _ : state) {
        if (allocated == numof_blocks) {
            state.PauseTiming();
            b.reserve(buffer_size);
            allocated = 0;
            state.ResumeTiming();
        }//-
        benchmark::DoNotOptimize(b.allocate_block(64));
        ++allocated;
    }//-
}//()
BENCHMARK(bm_blocks_allocate_block);

//block data access: not locked
static void bm_blocks_block_data(benchmark::State &state)
{
    blocks_allocator b;
    b.reserve(buffer_size);
    blocks_allocator::block_info blk = b.allocate_block(64);
    for (auto _ : state)
        benchmark::DoNotOptimize(blk.data());
}//()
BENCHMARK(bm_blocks_block_data);

//mutex cost under contention: locked query from many threads on one allocator
static blocks_allocator shared_blocks;

static void bm_blocks_locked_query_threads(benchmark::State &state)
{
    for (auto _ : state)
        benchmark::DoNotOptimize(shared_blocks.capacity());
}//()
BENCHMARK(bm_blocks_locked_query_threads)->Threads(1)->Threads(2)->Threads(4)->Threads(8);



//=======================
//----HOOK ALLOCATOR
//=======================
static void bm_hooks_allocate(benchmark::State &state)
{
    constexpr size_t numof_nodes = 1 << 14;
    hooks_allocator h;
    h.reserve(numof_nodes);
    size_t allocated = 0;   //local counter: full() would add one more lock
    for (auto _ : state) {
        if (allocated == numof_nodes) {
            state.PauseTiming();
            h.reserve(numof_nodes);
            allocated = 0;
            state.ResumeTiming();
        }//-
        benchmark::DoNotOptimize(h.allocate());
        ++allocated;
    }//-
}//()
BENCHMARK(bm_hooks_allocate);
