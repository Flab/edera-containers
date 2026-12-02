//
// edera - hash tables vs std::unordered_map
//   both reserve(n) for n elements, random uint32_t keys (as hash_sdbm gives them)
//

#include <benchmark/benchmark.h>

#include <random>
#include <unordered_map>
#include <vector>

#include "edera/hash_table/dyn_hstable.h"
#include "edera/hash_table/sub_hstable.h"

namespace {
    std::vector<uint32_t> make_keys(size_t n, uint32_t seed){
        std::mt19937 rng{seed};
        std::vector<uint32_t> keys;
        keys.reserve(n);
        while(keys.size() < n){
            const uint32_t k = rng();
            if(k != 0)
                keys.push_back(k);
        }
        return keys;
    }
}//{}



//=======================
//----FIND HIT
//=======================
static void bm_dhstable_find_hit(benchmark::State &state){
    const size_t n = size_t(state.range(0));
    const auto keys = make_keys(n, 1);
    edera::dhstable<uint64_t> t{n};
    for(uint32_t k : keys) t.insert(k, k);
    for(auto _ : state){
        uint64_t sum = 0;
        for(uint32_t k : keys) sum += *t.find(k);
        uint64_t result = sum;            //a copy: DoNotOptimize(sum) keeps sum on the stack,
        benchmark::DoNotOptimize(result); //stored every iteration (4K aliasing with the table)
    }
    state.SetItemsProcessed(int64_t(state.iterations() * n));
}

static void bm_sub_hstable_find_hit(benchmark::State &state){
    const size_t n = size_t(state.range(0));
    const auto keys = make_keys(n, 1);
    edera::blocks_allocator a;
    a.reserve(edera::blocks_allocator::aligned_size(edera::sub_hstable<uint64_t>::calculate_table_size(n)));
    edera::sub_hstable<uint64_t> t;
    t.reserve(a, n);
    for(uint32_t k : keys) t.insert(k, k);
    for(auto _ : state){
        uint64_t sum = 0;
        for(uint32_t k : keys) sum += *t.find(k);
        uint64_t result = sum;            //a copy: DoNotOptimize(sum) keeps sum on the stack,
        benchmark::DoNotOptimize(result); //stored every iteration (4K aliasing with the table)
    }
    state.SetItemsProcessed(int64_t(state.iterations() * n));
}

static void bm_unordered_map_find_hit(benchmark::State &state){
    const size_t n = size_t(state.range(0));
    const auto keys = make_keys(n, 1);
    std::unordered_map<uint32_t, uint64_t> m;
    m.reserve(n);
    for(uint32_t k : keys) m.emplace(k, k);
    for(auto _ : state){
        uint64_t sum = 0;
        for(uint32_t k : keys) sum += m.find(k)->second;
        uint64_t result = sum;            //a copy: DoNotOptimize(sum) keeps sum on the stack,
        benchmark::DoNotOptimize(result); //stored every iteration (4K aliasing with the table)
    }
    state.SetItemsProcessed(int64_t(state.iterations() * n));
}



//=======================
//----FIND MISS
//=======================
static void bm_dhstable_find_miss(benchmark::State &state){
    const size_t n = size_t(state.range(0));
    const auto keys   = make_keys(n, 1);
    const auto misses = make_keys(n, 2);
    edera::dhstable<uint64_t> t{n};
    for(uint32_t k : keys) t.insert(k, k);
    for(auto _ : state){
        size_t found = 0;
        for(uint32_t k : misses) found += t.contains(k);
        size_t result = found;
        benchmark::DoNotOptimize(result);
    }
    state.SetItemsProcessed(int64_t(state.iterations() * n));
}

static void bm_unordered_map_find_miss(benchmark::State &state){
    const size_t n = size_t(state.range(0));
    const auto keys   = make_keys(n, 1);
    const auto misses = make_keys(n, 2);
    std::unordered_map<uint32_t, uint64_t> m;
    m.reserve(n);
    for(uint32_t k : keys) m.emplace(k, k);
    for(auto _ : state){
        size_t found = 0;
        for(uint32_t k : misses) found += m.count(k);
        size_t result = found;
        benchmark::DoNotOptimize(result);
    }
    state.SetItemsProcessed(int64_t(state.iterations() * n));
}



//=======================
//----INSERT + REMOVE
//=======================
static void bm_dhstable_insert_remove(benchmark::State &state){
    const size_t n = size_t(state.range(0));
    const auto keys = make_keys(n, 1);
    edera::dhstable<uint64_t> t{n};
    for(auto _ : state){
        for(uint32_t k : keys) t.insert(k, k);
        for(uint32_t k : keys) t.remove(k);
        benchmark::DoNotOptimize(&t);
    }
    state.SetItemsProcessed(int64_t(state.iterations() * n));
}

static void bm_unordered_map_insert_remove(benchmark::State &state){
    const size_t n = size_t(state.range(0));
    const auto keys = make_keys(n, 1);
    std::unordered_map<uint32_t, uint64_t> m;
    m.reserve(n);
    for(auto _ : state){
        for(uint32_t k : keys) m.emplace(k, k);
        for(uint32_t k : keys) m.erase(k);
        benchmark::DoNotOptimize(&m);
    }
    state.SetItemsProcessed(int64_t(state.iterations() * n));
}



BENCHMARK(bm_dhstable_find_hit)          ->Arg(64)->Arg(1024)->Arg(65536);
BENCHMARK(bm_sub_hstable_find_hit)       ->Arg(64)->Arg(1024)->Arg(65536);
BENCHMARK(bm_unordered_map_find_hit)     ->Arg(64)->Arg(1024)->Arg(65536);
BENCHMARK(bm_dhstable_find_miss)         ->Arg(64)->Arg(1024)->Arg(65536);
BENCHMARK(bm_unordered_map_find_miss)    ->Arg(64)->Arg(1024)->Arg(65536);
BENCHMARK(bm_dhstable_insert_remove)     ->Arg(64)->Arg(1024)->Arg(65536);
BENCHMARK(bm_unordered_map_insert_remove)->Arg(64)->Arg(1024)->Arg(65536);
