//
// edera - benchmarks for edera/array/sub_array.h
// int references (std::vector push/index/iterator) are in fix_array_bench.cpp: same sizes
//

#include <benchmark/benchmark.h>

#include <cstring>
#include <numeric>
#include <vector>

#include "edera/array/sub_array.h"

using edera::blocks_allocator;
using edera::sub_array;



namespace {
    constexpr size_t numof_elements = 1 << 12;

    //owns a heap buffer, no pointer to itself: relocatable, not trivially copyable
    struct heap_text
    {
        char  *data {nullptr};
        size_t size {0};

        heap_text(size_t n, char c) : data{new char[n]}, size{n} { std::memset(data, c, n); }
        heap_text(heap_text &&o)noexcept : data{o.data}, size{o.size} { o.data = nullptr; o.size = 0; }
        heap_text(const heap_text &) = delete;
        heap_text& operator =(const heap_text&) = delete;
        ~heap_text(){ delete[] data; }
    };
}//{}

template<> struct edera::is_trivially_relocatable<heap_text> : std::true_type {};



//=======================
//----PUSH
//=======================
static void bm_sub_array_push(benchmark::State &state)
{
    blocks_allocator alloc;
    alloc.reserve(numof_elements * sizeof(int));
    sub_array<int> a;
    a.reserve(alloc, numof_elements);
    benchmark::DoNotOptimize(&a);
    for (auto _ : state) {
        a.clear();
        for (size_t i = 0; i < numof_elements; ++i)
            a.push(int(i));
        benchmark::DoNotOptimize(a.data());
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_sub_array_push);




//=======================
//----ACCESS
//=======================
static void bm_sub_array_index_sum(benchmark::State &state)
{
    blocks_allocator alloc;
    alloc.reserve(numof_elements * sizeof(int));
    sub_array<int> a;
    a.reserve(alloc, numof_elements);
    for (size_t i = 0; i < numof_elements; ++i)
        a.push(int(i));
    benchmark::DoNotOptimize(&a);      //size unknown to the optimizer, as in real code
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < numof_elements; ++i)
            sum += a[i];               //bounds checked
        benchmark::DoNotOptimize(sum);
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_sub_array_index_sum);

static void bm_sub_array_iterator_sum(benchmark::State &state)
{
    blocks_allocator alloc;
    alloc.reserve(numof_elements * sizeof(int));
    sub_array<int> a;
    a.reserve(alloc, numof_elements);
    for (size_t i = 0; i < numof_elements; ++i)
        a.push(int(i));
    benchmark::DoNotOptimize(&a);
    for (auto _ : state)
        benchmark::DoNotOptimize(std::accumulate(a.begin(), a.end(), 0));
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_sub_array_iterator_sum);





//=======================
//----NON TRIVIAL
//=======================
static void bm_sub_array_emplace_heap_text(benchmark::State &state)
{
    blocks_allocator alloc;
    alloc.reserve(1024 * sizeof(heap_text));
    sub_array<heap_text> a;
    a.reserve(alloc, 1024);
    for (auto _ : state) {
        a.clear();
        for (size_t i = 0; i < 1024; ++i)
            a.emplace(size_t(8), 'x');
        benchmark::DoNotOptimize(a.data());
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * 1024);
}//()
BENCHMARK(bm_sub_array_emplace_heap_text);

static void bm_vector_emplace_back_heap_text_ref(benchmark::State &state)
{
    std::vector<heap_text> v;
    v.reserve(1024);
    for (auto _ : state) {
        v.clear();
        for (size_t i = 0; i < 1024; ++i)
            v.emplace_back(size_t(8), 'x');
        benchmark::DoNotOptimize(v.data());
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * 1024);
}//()
BENCHMARK(bm_vector_emplace_back_heap_text_ref);



//=======================
//----REAL USE: TYPED BLOCKS IN ONE BUFFER
//=======================
//position and velocity live in two blocks of the same allocator (one allocation);
//the reference uses one std::vector per type (one allocation each)
namespace {
    struct position { float x, y, z; };
    struct velocity { float x, y, z; };

    constexpr float dt = 0.016f;
}//{}

static void bm_sub_array_integrate_index(benchmark::State &state)
{
    const size_t n = size_t(state.range(0));
    blocks_allocator alloc;
    alloc.reserve(blocks_allocator::aligned_size(sub_array<position>::calculate_array_size(n)) +
                  blocks_allocator::aligned_size(sub_array<velocity>::calculate_array_size(n)));
    sub_array<position> pos;
    sub_array<velocity> vel;
    pos.reserve_and_init(alloc, n);
    vel.reserve(alloc, n);
    for (size_t i = 0; i < n; ++i)
        vel.push(velocity{1.0f, float(i), 0.5f});
    benchmark::DoNotOptimize(&pos);
    benchmark::DoNotOptimize(&vel);
    for (auto _ : state) {
        for (size_t i = 0; i < n; ++i) {
            pos[i].x += vel[i].x * dt;
            pos[i].y += vel[i].y * dt;
            pos[i].z += vel[i].z * dt;
        }//-
        benchmark::ClobberMemory();
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(n));
}//()
BENCHMARK(bm_sub_array_integrate_index)->Arg(1 << 10)->Arg(1 << 14)->Arg(1 << 18);

static void bm_sub_array_integrate_data(benchmark::State &state)
{
    const size_t n = size_t(state.range(0));
    blocks_allocator alloc;
    alloc.reserve(blocks_allocator::aligned_size(sub_array<position>::calculate_array_size(n)) +
                  blocks_allocator::aligned_size(sub_array<velocity>::calculate_array_size(n)));
    sub_array<position> pos;
    sub_array<velocity> vel;
    pos.reserve_and_init(alloc, n);
    vel.reserve(alloc, n);
    for (size_t i = 0; i < n; ++i)
        vel.push(velocity{1.0f, float(i), 0.5f});
    benchmark::DoNotOptimize(&pos);
    benchmark::DoNotOptimize(&vel);
    for (auto _ : state) {
        position       *p = pos.data();     //pointers taken once: valid until allocator expand()
        const velocity *v = vel.data();
        const size_t    size = pos.size();
        for (size_t i = 0; i < size; ++i) {
            p[i].x += v[i].x * dt;
            p[i].y += v[i].y * dt;
            p[i].z += v[i].z * dt;
        }//-
        benchmark::ClobberMemory();
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(n));
}//()
BENCHMARK(bm_sub_array_integrate_data)->Arg(1 << 10)->Arg(1 << 14)->Arg(1 << 18);

static void bm_vector_integrate_index_ref(benchmark::State &state)
{
    const size_t n = size_t(state.range(0));
    std::vector<position> pos(n, position{0, 0, 0});
    std::vector<velocity> vel;
    vel.reserve(n);
    for (size_t i = 0; i < n; ++i)
        vel.push_back(velocity{1.0f, float(i), 0.5f});
    benchmark::DoNotOptimize(&pos);
    benchmark::DoNotOptimize(&vel);
    for (auto _ : state) {
        for (size_t i = 0; i < n; ++i) {
            pos[i].x += vel[i].x * dt;
            pos[i].y += vel[i].y * dt;
            pos[i].z += vel[i].z * dt;
        }//-
        benchmark::ClobberMemory();
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(n));
}//()
BENCHMARK(bm_vector_integrate_index_ref)->Arg(1 << 10)->Arg(1 << 14)->Arg(1 << 18);
