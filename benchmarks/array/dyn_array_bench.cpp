//
// edera - benchmarks for edera/array/dyn_array.h (std::vector as reference)
//

#include <benchmark/benchmark.h>

#include <numeric>
#include <string>
#include <vector>

#include "edera/array/dyn_array.h"

using edera::darray;



namespace {
    constexpr size_t numof_elements = 1 << 16;
}



//=======================
//----PUSH (reserved)
//=======================
static void bm_darray_push(benchmark::State &state)
{
    darray<int> a;
    a.reserve(numof_elements);
    for (auto _ : state) {
        a.clear();
        for (size_t i = 0; i < numof_elements; ++i)
            a.push(int(i));
        benchmark::DoNotOptimize(a.data());
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_darray_push);

static void bm_vector_push_back(benchmark::State &state)
{
    std::vector<int> v;
    v.reserve(numof_elements);
    for (auto _ : state) {
        v.clear();
        for (size_t i = 0; i < numof_elements; ++i)
            v.push_back(int(i));
        benchmark::DoNotOptimize(v.data());
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_vector_push_back);



//=======================
//----PUSH (growing)
//=======================
static void bm_darray_push_expand(benchmark::State &state)
{
    for (auto _ : state) {
        darray<int> a;
        for (size_t i = 0; i < numof_elements; ++i)
            a.push_expand(int(i));
        benchmark::DoNotOptimize(a.data());
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_darray_push_expand);

static void bm_vector_push_back_growing(benchmark::State &state)
{
    for (auto _ : state) {
        std::vector<int> v;
        for (size_t i = 0; i < numof_elements; ++i)
            v.push_back(int(i));
        benchmark::DoNotOptimize(v.data());
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_vector_push_back_growing);



//=======================
//----ACCESS
//=======================
static void bm_darray_index_sum(benchmark::State &state)
{
    darray<int> a(numof_elements);
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < numof_elements; ++i)
            sum += a[i];               //bounds checked
        benchmark::DoNotOptimize(sum);
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_darray_index_sum);

static void bm_darray_iterator_sum(benchmark::State &state)
{
    darray<int> a(numof_elements);
    for (auto _ : state)
        benchmark::DoNotOptimize(std::accumulate(a.begin(), a.end(), 0));
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_darray_iterator_sum);

static void bm_vector_index_sum(benchmark::State &state)
{
    std::vector<int> v(numof_elements);
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < numof_elements; ++i)
            sum += v[i];               //not checked
        benchmark::DoNotOptimize(sum);
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_vector_index_sum);



//=======================
//----NON TRIVIAL
//=======================
static void bm_darray_emplace_string(benchmark::State &state)
{
    darray<std::string> a;
    a.reserve(1024);
    for (auto _ : state) {
        a.clear();
        for (size_t i = 0; i < 1024; ++i)
            a.emplace(size_t(8), 'x');
        benchmark::DoNotOptimize(a.data());
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * 1024);
}//()
BENCHMARK(bm_darray_emplace_string);

static void bm_vector_emplace_back_string(benchmark::State &state)
{
    std::vector<std::string> v;
    v.reserve(1024);
    for (auto _ : state) {
        v.clear();
        for (size_t i = 0; i < 1024; ++i)
            v.emplace_back(size_t(8), 'x');
        benchmark::DoNotOptimize(v.data());
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * 1024);
}//()
BENCHMARK(bm_vector_emplace_back_string);
