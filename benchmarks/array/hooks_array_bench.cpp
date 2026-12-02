//
// edera - benchmarks for edera/array/hooks_array.h
// real use: each component type in its own node of one hooks_allocator, reached by handle
//

#include <benchmark/benchmark.h>

#include <vector>

#include "edera/array/hooks_array.h"

using edera::hooks_allocator;
using edera::hooks_array;



namespace {
    struct position { float x, y, z; };
    struct velocity { float x, y, z; };

    constexpr float dt = 0.016f;

    //two nodes of one allocator: position and velocity, n elements each
    struct world
    {
        hooks_allocator      allocator;
        hooks_array<position> pos;
        hooks_array<velocity> vel;

        explicit world(size_t n){
            allocator.reserve(2);
            pos.reserve(allocator, n, 1);
            vel.reserve(allocator, n, 2);
            for (size_t i = 0; i < n; ++i){
                pos.push(position{0, 0, 0});
                vel.push(velocity{1.0f, float(i), 0.5f});
            }//-
        }//()
    };
}//{}



//=================
//----PUSH + CLEAR
//=================
static void bm_hooks_array_push(benchmark::State &state)
{
    const size_t n = size_t(state.range(0));
    hooks_allocator allocator;
    allocator.reserve(1);
    hooks_array<position> pos;
    pos.reserve(allocator, n, 1);
    benchmark::DoNotOptimize(&pos);
    for (auto _ : state) {
        for (size_t i = 0; i < n; ++i)
            pos.push(position{float(i), 0, 0});
        benchmark::ClobberMemory();
        pos.clear();
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(n));
}//()
BENCHMARK(bm_hooks_array_push)->Arg(1 << 10)->Arg(1 << 14);

static void bm_vector_push_ref(benchmark::State &state)
{
    const size_t n = size_t(state.range(0));
    std::vector<position> pos;
    pos.reserve(n);
    benchmark::DoNotOptimize(&pos);
    for (auto _ : state) {
        for (size_t i = 0; i < n; ++i)
            pos.push_back(position{float(i), 0, 0});
        benchmark::ClobberMemory();
        pos.clear();
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(n));
}//()
BENCHMARK(bm_vector_push_ref)->Arg(1 << 10)->Arg(1 << 14);



//=======================
//----REAL USE: INTEGRATE
//=======================
static void bm_hooks_array_integrate_index(benchmark::State &state)
{
    const size_t n = size_t(state.range(0));
    world w(n);
    benchmark::DoNotOptimize(&w);
    for (auto _ : state) {
        for (size_t i = 0; i < n; ++i) {
            w.pos[i].x += w.vel[i].x * dt;
            w.pos[i].y += w.vel[i].y * dt;
            w.pos[i].z += w.vel[i].z * dt;
        }//-
        benchmark::ClobberMemory();
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(n));
}//()
BENCHMARK(bm_hooks_array_integrate_index)->Arg(1 << 10)->Arg(1 << 14)->Arg(1 << 18);

static void bm_hooks_array_integrate_data(benchmark::State &state)
{
    const size_t n = size_t(state.range(0));
    world w(n);
    benchmark::DoNotOptimize(&w);
    for (auto _ : state) {
        position       *p = w.pos.data();   //pointers taken once: valid until expand()
        const velocity *v = w.vel.data();
        const size_t    size = w.pos.size();
        for (size_t i = 0; i < size; ++i) {
            p[i].x += v[i].x * dt;
            p[i].y += v[i].y * dt;
            p[i].z += v[i].z * dt;
        }//-
        benchmark::ClobberMemory();
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(n));
}//()
BENCHMARK(bm_hooks_array_integrate_data)->Arg(1 << 10)->Arg(1 << 14)->Arg(1 << 18);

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
