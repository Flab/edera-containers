//
// edera - benchmarks for object_pool vs new/delete and std::pmr pools (unsynchronized and synchronized)
//
// real use: a game keeps ~1024 live objects of a few types (particles, bullets, enemies);
// every frame some die and new ones are born in their place, in random order
//

#include <benchmark/benchmark.h>

#include <memory_resource>
#include <new>
#include <algorithm>
#include <random>
#include <vector>

#include "edera/pool/object_pool.h"

namespace {

    struct bullet   { float pos[2]; float vel[2]; };                  //16 bytes
    struct enemy    { float pos[3]; int hp; float data[12]; };        //64 bytes
    struct particle { float pos[3]; float vel[3]; float life; int id; }; //32 bytes

    constexpr size_t k_live  = 1024;
    constexpr size_t k_steps = 1024;   //deaths + births per iteration

    //random victims, the same for every implementation
    const std::vector<size_t>& victims(){
        static const std::vector<size_t> v = []{
            std::mt19937 rng{42};
            std::vector<size_t> r(k_steps);
            for(auto &i : r) i = rng() % k_live;
            return r;
        }();
        return v;
    }

    //----the three implementations, same interface
    struct edera_pool{
        edera::object_pool pool;
        edera_pool(){
            //particle declared last: allocate<particle> finds the region after the others
            pool.reserve({edera::object_pool::layout<bullet>(k_live),
                          edera::object_pool::layout<enemy>(k_live),
                          edera::object_pool::layout<particle>(k_live)});
        }
        particle* make(int id){ return pool.allocate<particle>(particle{{0,0,0},{1,1,1},1.f,id}); }
        void      kill(particle *p){ pool.deallocate(p); }
    };

    struct std_new{
        particle* make(int id){ return new particle{{0,0,0},{1,1,1},1.f,id}; }
        void      kill(particle *p){ delete p; }
    };

    struct std_pmr{
        std::pmr::unsynchronized_pool_resource res;
        particle* make(int id){ return ::new(res.allocate(sizeof(particle), alignof(particle))) particle{{0,0,0},{1,1,1},1.f,id}; }
        void      kill(particle *p){ p->~particle(); res.deallocate(p, sizeof(particle), alignof(particle)); }
    };


    //the thread-safe STL pool: object_pool locks too (pool_allocator mutex)
    struct std_pmr_sync{
        std::pmr::synchronized_pool_resource res;
        particle* make(int id){ return ::new(res.allocate(sizeof(particle), alignof(particle))) particle{{0,0,0},{1,1,1},1.f,id}; }
        void      kill(particle *p){ p->~particle(); res.deallocate(p, sizeof(particle), alignof(particle)); }
    };


    //k_live objects alive; each step one random object dies and a new one takes its place
    template <typename IMPL>
    void churn(benchmark::State &state){
        IMPL impl;
        std::vector<particle*> live(k_live);
        int id = 0;
        for(auto &p : live) p = impl.make(id++);
        const std::vector<size_t> &v = victims();
        for(auto _ : state){
            for(size_t i : v){
                impl.kill(live[i]);
                live[i] = impl.make(id++);
            }
            benchmark::DoNotOptimize(live.data());
            benchmark::ClobberMemory();
        }
        for(auto p : live) impl.kill(p);
        state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(k_steps));
    }

    //a burst: k_live objects born, then all die in random order
    template <typename IMPL>
    void burst(benchmark::State &state){
        IMPL impl;
        std::vector<particle*> live(k_live);
        std::vector<size_t> order(k_live);
        for(size_t i = 0; i < k_live; ++i) order[i] = i;
        std::shuffle(order.begin(), order.end(), std::mt19937{7});
        for(auto _ : state){
            int id = 0;
            for(auto &p : live) p = impl.make(id++);
            benchmark::DoNotOptimize(live.data());
            for(size_t i : order) impl.kill(live[i]);
            benchmark::ClobberMemory();
        }
        state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(k_live));
    }

    //walk the live objects (they are what a system updates every frame)
    template <typename IMPL>
    void walk_after_churn(benchmark::State &state){
        IMPL impl;
        std::vector<particle*> live(k_live);
        int id = 0;
        for(auto &p : live) p = impl.make(id++);
        for(size_t i : victims()){ impl.kill(live[i]); live[i] = impl.make(id++); }
        for(auto _ : state){
            float sum = 0;
            for(particle *p : live) sum += p->life + p->pos[0];
            benchmark::DoNotOptimize(sum);
        }
        for(auto p : live) impl.kill(p);
        state.SetItemsProcessed(int64_t(state.iterations()) * int64_t(k_live));
    }

}//{}

BENCHMARK_TEMPLATE(churn, std_new);
BENCHMARK_TEMPLATE(churn, std_pmr);
BENCHMARK_TEMPLATE(churn, std_pmr_sync);
BENCHMARK_TEMPLATE(churn, edera_pool);
BENCHMARK_TEMPLATE(burst, std_new);
BENCHMARK_TEMPLATE(burst, std_pmr);
BENCHMARK_TEMPLATE(burst, std_pmr_sync);
BENCHMARK_TEMPLATE(burst, edera_pool);
BENCHMARK_TEMPLATE(walk_after_churn, std_new);
BENCHMARK_TEMPLATE(walk_after_churn, std_pmr);
BENCHMARK_TEMPLATE(walk_after_churn, std_pmr_sync);
BENCHMARK_TEMPLATE(walk_after_churn, edera_pool);
