//
// edera - benchmarks for xqueue / dqueue vs std::queue (std::deque)
//
// real use: a steady stream of work items (event/job queue), the queue stays around
// half full and wraps around continuously
//

#include <benchmark/benchmark.h>

#include <queue>

#include "edera/queue/fix_queue.h"
#include "edera/queue/dyn_queue.h"

namespace {

    struct job { int id; float payload[3]; };

    constexpr size_t k_capacity = 256;

    template <typename Q>
    void stream(benchmark::State &state, Q &q){
        int id = 0;
        for(size_t i = 0; i < k_capacity / 2; ++i)
            q.push(job{id++, {1.f, 2.f, 3.f}});
        for(auto _ : state){
            for(int i = 0; i < 1024; ++i){
                q.push(job{id++, {1.f, 2.f, 3.f}});
                benchmark::DoNotOptimize(q.front().id);
                q.pop();
            }
            benchmark::ClobberMemory();
        }
        state.SetItemsProcessed(int64_t(state.iterations()) * 1024);
    }

}//{}

static void bm_stream_std_queue(benchmark::State &state){
    std::queue<job> q;
    benchmark::DoNotOptimize(&q);
    stream(state, q);
}
BENCHMARK(bm_stream_std_queue);

static void bm_stream_dqueue(benchmark::State &state){
    edera::dqueue<job> q{k_capacity};
    benchmark::DoNotOptimize(&q);
    stream(state, q);
}
BENCHMARK(bm_stream_dqueue);

static void bm_stream_xqueue(benchmark::State &state){
    edera::xqueue<job, k_capacity> q;
    benchmark::DoNotOptimize(&q);
    stream(state, q);
}
BENCHMARK(bm_stream_xqueue);
