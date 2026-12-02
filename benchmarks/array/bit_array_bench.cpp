//
// edera - benchmarks for edera/array/bit_array.h (std::bitset as reference)
//

#include <benchmark/benchmark.h>

#include <bitset>

#include "edera/array/bit_array.h"

using edera::bit_array;



namespace {
    constexpr size_t numof_bits = 1 << 12;
}



//=======================
//----SET / CLEAR
//=======================
static void bm_bit_array_set_clear(benchmark::State &state)
{
    bit_array<numof_bits> b;
    benchmark::DoNotOptimize(&b);
    for (auto _ : state) {
        for (size_t i = 0; i < numof_bits; i += 3)
            b.set_bit(i);
        for (size_t i = 0; i < numof_bits; i += 5)
            b.clear_bit(i);
        benchmark::DoNotOptimize(&b);
        benchmark::ClobberMemory();
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_bits / 3 + numof_bits / 5));
}//()
BENCHMARK(bm_bit_array_set_clear);

static void bm_bitset_set_clear_ref(benchmark::State &state)
{
    std::bitset<numof_bits> b;
    benchmark::DoNotOptimize(&b);
    for (auto _ : state) {
        for (size_t i = 0; i < numof_bits; i += 3)
            b.set(i);                  //not checked
        for (size_t i = 0; i < numof_bits; i += 5)
            b.reset(i);
        benchmark::DoNotOptimize(&b);
        benchmark::ClobberMemory();
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_bits / 3 + numof_bits / 5));
}//()
BENCHMARK(bm_bitset_set_clear_ref);



//=======================
//----READ
//=======================
static void bm_bit_array_read_all(benchmark::State &state)
{
    bit_array<numof_bits> b;
    for (size_t i = 0; i < numof_bits; i += 3)
        b.set_bit(i);
    benchmark::DoNotOptimize(&b);
    for (auto _ : state) {
        size_t on = 0;
        for (size_t i = 0; i < numof_bits; ++i)
            on += b[i];
        benchmark::DoNotOptimize(on);
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_bits));
}//()
BENCHMARK(bm_bit_array_read_all);

static void bm_bitset_read_all_ref(benchmark::State &state)
{
    std::bitset<numof_bits> b;
    for (size_t i = 0; i < numof_bits; i += 3)
        b.set(i);
    benchmark::DoNotOptimize(&b);
    for (auto _ : state) {
        size_t on = 0;
        for (size_t i = 0; i < numof_bits; ++i)
            on += b[i];
        benchmark::DoNotOptimize(on);
    }//-
    state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(numof_bits));
}//()
BENCHMARK(bm_bitset_read_all_ref);



//=======================
//----WHOLE ARRAY
//=======================
static void bm_bit_array_fill_clear_compare(benchmark::State &state)
{
    bit_array<numof_bits> a;
    bit_array<numof_bits> b;
    benchmark::DoNotOptimize(&a);
    benchmark::DoNotOptimize(&b);
    for (auto _ : state) {
        a.fill();
        b.clear();
        benchmark::DoNotOptimize(a == b);
        benchmark::ClobberMemory();
    }//-
    state.SetBytesProcessed(int64_t(state.iterations()) * int64_t(3 * sizeof(a)));
}//()
BENCHMARK(bm_bit_array_fill_clear_compare);

static void bm_bitset_fill_clear_compare_ref(benchmark::State &state)
{
    std::bitset<numof_bits> a;
    std::bitset<numof_bits> b;
    benchmark::DoNotOptimize(&a);
    benchmark::DoNotOptimize(&b);
    for (auto _ : state) {
        a.set();
        b.reset();
        benchmark::DoNotOptimize(a == b);
        benchmark::ClobberMemory();
    }//-
    state.SetBytesProcessed(int64_t(state.iterations()) * int64_t(3 * sizeof(a)));
}//()
BENCHMARK(bm_bitset_fill_clear_compare_ref);
