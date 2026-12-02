//
// edera - benchmarks for edera/array/kns_array.h (std::array as reference)
//

#include <benchmark/benchmark.h>

#include <array>
#include <numeric>

#include "edera/array/kns_array.h"

using edera::karray;



namespace {
    constexpr size_t numof_elements = 1 << 12;   //16 KiB of int: fits on the stack
}



//=======================
//----ACCESS
//=======================
static void bm_karray_index_sum(benchmark::State &state)
{
    karray<int, numof_elements> a{};
    benchmark::DoNotOptimize(&a);      //contents unknown to the optimizer, as in real code
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < numof_elements; ++i)
            sum += a[i];               //bounds checked
        benchmark::DoNotOptimize(sum);
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_karray_index_sum);

static void bm_karray_iterator_sum(benchmark::State &state)
{
    karray<int, numof_elements> a{};
    benchmark::DoNotOptimize(&a);
    for (auto _ : state)
        benchmark::DoNotOptimize(std::accumulate(a.begin(), a.end(), 0));
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_karray_iterator_sum);

static void bm_std_array_index_sum_ref(benchmark::State &state)
{
    std::array<int, numof_elements> a{};
    benchmark::DoNotOptimize(&a);
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < numof_elements; ++i)
            sum += a[i];               //not checked
        benchmark::DoNotOptimize(sum);
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_std_array_index_sum_ref);

static void bm_std_array_iterator_sum_ref(benchmark::State &state)
{
    std::array<int, numof_elements> a{};
    benchmark::DoNotOptimize(&a);
    for (auto _ : state)
        benchmark::DoNotOptimize(std::accumulate(a.begin(), a.end(), 0));
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_std_array_iterator_sum_ref);



//=======================
//----COPY
//=======================
static void bm_karray_copy(benchmark::State &state)
{
    karray<int, numof_elements> a{};
    karray<int, numof_elements> b{};
    benchmark::DoNotOptimize(&a);
    for (auto _ : state) {
        b = a;                         //trivially copyable: one memcpy
        benchmark::DoNotOptimize(&b);
        benchmark::ClobberMemory();
    }//-
    state.SetBytesProcessed(int64_t(state.iterations()) * int64_t(sizeof(a)));
}//()
BENCHMARK(bm_karray_copy);

static void bm_std_array_copy_ref(benchmark::State &state)
{
    std::array<int, numof_elements> a{};
    std::array<int, numof_elements> b{};
    benchmark::DoNotOptimize(&a);
    for (auto _ : state) {
        b = a;
        benchmark::DoNotOptimize(&b);
        benchmark::ClobberMemory();
    }//-
    state.SetBytesProcessed(int64_t(state.iterations()) * int64_t(sizeof(a)));
}//()
BENCHMARK(bm_std_array_copy_ref);



//=======================
//----REAL USE
//=======================
//4x4 float matrix product, row major: the typical small fixed array of a game engine
template <typename M>
static M mat4_mul(const M &_a, const M &_b)
{
    M r{};
    for (size_t row = 0; row < 4; ++row)
        for (size_t col = 0; col < 4; ++col) {
            float v = 0.0f;
            for (size_t k = 0; k < 4; ++k)
                v += _a[row * 4 + k] * _b[k * 4 + col];
            r[row * 4 + col] = v;
        }//-
    return r;
}//()

template <typename M>
static void bm_mat4_chain(benchmark::State &state)
{
    constexpr size_t numof_matrices = 1024;
    static M mats[numof_matrices];     //static: not on the stack
    for (size_t m = 0; m < numof_matrices; ++m)
        for (size_t i = 0; i < 16; ++i)
            mats[m][i] = float((m + i) % 7) * 0.125f;
    benchmark::DoNotOptimize(&mats);
    for (auto _ : state) {
        M acc{};
        for (size_t i = 0; i < 16; i += 5)
            acc[i] = 1.0f;             //identity
        for (size_t m = 0; m < numof_matrices; ++m)
            acc = mat4_mul(acc, mats[m]);
        benchmark::DoNotOptimize(&acc);
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_matrices));
}//()
BENCHMARK_TEMPLATE(bm_mat4_chain, karray<float, 16>);
BENCHMARK_TEMPLATE(bm_mat4_chain, std::array<float, 16>);
