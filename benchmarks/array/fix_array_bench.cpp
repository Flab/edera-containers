//
// edera - benchmarks for edera/array/fix_array.h (std::vector reserved and darray as reference)
//

#include <benchmark/benchmark.h>

#include <numeric>
#include <string>
#include <vector>

#include "edera/array/dyn_array.h"
#include "edera/array/fix_array.h"

using edera::darray;
using edera::xarray;



namespace {
    constexpr size_t numof_elements = 1 << 12;   //16 KiB of int: fits on the stack
}



//=======================
//----PUSH
//=======================
static void bm_xarray_push(benchmark::State &state)
{
    xarray<int, numof_elements> a;
    for (auto _ : state) {
        a.clear();
        for (size_t i = 0; i < numof_elements; ++i)
            a.push(int(i));
        benchmark::DoNotOptimize(a.data());
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_xarray_push);

static void bm_darray_push_ref(benchmark::State &state)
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
BENCHMARK(bm_darray_push_ref);

static void bm_vector_push_back_ref(benchmark::State &state)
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
BENCHMARK(bm_vector_push_back_ref);



//=======================
//----ACCESS
//=======================
static void bm_xarray_index_sum(benchmark::State &state)
{
    xarray<int, numof_elements> a;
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
BENCHMARK(bm_xarray_index_sum);

static void bm_xarray_iterator_sum(benchmark::State &state)
{
    xarray<int, numof_elements> a;
    for (size_t i = 0; i < numof_elements; ++i)
        a.push(int(i));
    benchmark::DoNotOptimize(&a);      //size unknown to the optimizer, as in real code
    for (auto _ : state)
        benchmark::DoNotOptimize(std::accumulate(a.begin(), a.end(), 0));
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_xarray_iterator_sum);

static void bm_vector_index_sum_ref(benchmark::State &state)
{
    std::vector<int> v(numof_elements);
    benchmark::DoNotOptimize(&v);      //size unknown to the optimizer, as for xarray
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < numof_elements; ++i)
            sum += v[i];               //not checked
        benchmark::DoNotOptimize(sum);
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_vector_index_sum_ref);

static void bm_vector_iterator_sum_ref(benchmark::State &state)
{
    std::vector<int> v(numof_elements);
    benchmark::DoNotOptimize(&v);      //size unknown to the optimizer, as for xarray
    for (auto _ : state)
        benchmark::DoNotOptimize(std::accumulate(v.begin(), v.end(), 0));
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_elements));
}//()
BENCHMARK(bm_vector_iterator_sum_ref);



//=======================
//----NON TRIVIAL
//=======================
static void bm_xarray_emplace_string(benchmark::State &state)
{
    xarray<std::string, 1024> a;
    for (auto _ : state) {
        a.clear();
        for (size_t i = 0; i < 1024; ++i)
            a.emplace(size_t(8), 'x');
        benchmark::DoNotOptimize(a.data());
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * 1024);
}//()
BENCHMARK(bm_xarray_emplace_string);

static void bm_vector_emplace_back_string_ref(benchmark::State &state)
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
BENCHMARK(bm_vector_emplace_back_string_ref);



//=======================
//----LIFECYCLE
//=======================
//Create + fill + destroy every iteration: here std::vector pays malloc/free,
//xarray only the stack frame. Small N is where the allocation weighs most.
template<size_t N>
static void bm_xarray_lifecycle(benchmark::State &state)
{
    for (auto _ : state) {
        xarray<int, N> a;
        benchmark::DoNotOptimize(&a);  //keep the container opaque to the optimizer
        for (size_t i = 0; i < N; ++i)
            a.push(int(i));
        benchmark::DoNotOptimize(a.data());
        benchmark::ClobberMemory();
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(N));
}//()
BENCHMARK_TEMPLATE(bm_xarray_lifecycle, 16);
BENCHMARK_TEMPLATE(bm_xarray_lifecycle, 256);
BENCHMARK_TEMPLATE(bm_xarray_lifecycle, numof_elements);

template<size_t N>
static void bm_vector_lifecycle_ref(benchmark::State &state)
{
    for (auto _ : state) {
        std::vector<int> v;
        v.reserve(N);                  //one malloc, as fair as possible
        benchmark::DoNotOptimize(&v);
        for (size_t i = 0; i < N; ++i)
            v.push_back(int(i));
        benchmark::DoNotOptimize(v.data());
        benchmark::ClobberMemory();
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(N));
}//()
BENCHMARK_TEMPLATE(bm_vector_lifecycle_ref, 16);
BENCHMARK_TEMPLATE(bm_vector_lifecycle_ref, 256);
BENCHMARK_TEMPLATE(bm_vector_lifecycle_ref, numof_elements);
