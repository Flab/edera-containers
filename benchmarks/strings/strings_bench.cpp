//
// edera - benchmarks for kstring / xstring / dstring vs std::string
//
// real use: build a path or a log line from small pieces, copy and compare short names
// (asset/entity names), convert numbers to text
//

#include <benchmark/benchmark.h>

#include <string>

#include "edera/strings/kns_string.h"
#include "edera/strings/fix_string.h"
#include "edera/strings/dyn_string.h"

using edera::kstring;
using edera::xstring;
using edera::dstring;

namespace {
    const char *const k_words[8] = {"assets/", "models/", "terrain", "_", "lod", "2", ".obj", "|"};
}//{}



//=====================================================================================
//----BUILD: append 64 small pieces to an empty string, then drop it
//=====================================================================================
static void bm_build_std_string(benchmark::State &state){
    for(auto _ : state){
        std::string s;
        for(int i = 0; i < 64; ++i)
            s += k_words[i & 7];
        benchmark::DoNotOptimize(&s);
        benchmark::DoNotOptimize(s.size());
    }
}
BENCHMARK(bm_build_std_string);

static void bm_build_dstring_append(benchmark::State &state){
    for(auto _ : state){
        dstring s;
        for(int i = 0; i < 64; ++i)
            s.append_frw(k_words[i & 7]);
        benchmark::DoNotOptimize(&s);
        benchmark::DoNotOptimize(s.length());
    }
}
BENCHMARK(bm_build_dstring_append);

static void bm_build_dstring_reserved_cat(benchmark::State &state){
    for(auto _ : state){
        dstring s;
        s.reserve(512);
        for(int i = 0; i < 64; ++i)
            s.cat(k_words[i & 7]);
        benchmark::DoNotOptimize(&s);
        benchmark::DoNotOptimize(s.length());
    }
}
BENCHMARK(bm_build_dstring_reserved_cat);

static void bm_build_std_string_reserved(benchmark::State &state){
    for(auto _ : state){
        std::string s;
        s.reserve(512);
        for(int i = 0; i < 64; ++i)
            s += k_words[i & 7];
        benchmark::DoNotOptimize(&s);
        benchmark::DoNotOptimize(s.size());
    }
}
BENCHMARK(bm_build_std_string_reserved);

static void bm_build_xstring(benchmark::State &state){
    for(auto _ : state){
        xstring<512> s;
        for(int i = 0; i < 64; ++i)
            s.append(k_words[i & 7]);
        benchmark::DoNotOptimize(&s);
        benchmark::DoNotOptimize(s.length());
    }
}
BENCHMARK(bm_build_xstring);



//=====================================================================================
//----COPY a short name (fits std::string's small buffer) and a long one
//=====================================================================================
template <typename S>
static void copy_bench(benchmark::State &state, const S &src){
    for(auto _ : state){
        S c{src};
        benchmark::DoNotOptimize(&c);
    }
}
static void bm_copy_short_std_string(benchmark::State &state){ copy_bench(state, std::string{"player_01"}); }
static void bm_copy_short_xstring   (benchmark::State &state){ copy_bench(state, xstring<32>{"player_01"}); }
static void bm_copy_short_dstring   (benchmark::State &state){ copy_bench(state, dstring{"player_01"}); }
static void bm_copy_long_std_string (benchmark::State &state){ copy_bench(state, std::string{"assets/models/terrain/forest_lod2.obj"}); }
static void bm_copy_long_xstring    (benchmark::State &state){ copy_bench(state, xstring<64>{"assets/models/terrain/forest_lod2.obj"}); }
static void bm_copy_long_dstring    (benchmark::State &state){ copy_bench(state, dstring{"assets/models/terrain/forest_lod2.obj"}); }
BENCHMARK(bm_copy_short_std_string);
BENCHMARK(bm_copy_short_xstring);
BENCHMARK(bm_copy_short_dstring);
BENCHMARK(bm_copy_long_std_string);
BENCHMARK(bm_copy_long_xstring);
BENCHMARK(bm_copy_long_dstring);



//=====================================================================================
//----COMPARE: equal names (worst case, whole compare)
//=====================================================================================
template <typename S>
static void compare_bench(benchmark::State &state, const S &a, const S &b){
    for(auto _ : state){
        bool eq = (a == b);
        benchmark::DoNotOptimize(eq);
        benchmark::ClobberMemory();
    }
}
static void bm_compare_std_string(benchmark::State &state){ compare_bench(state, std::string{"assets/models/terrain.obj"}, std::string{"assets/models/terrain.obj"}); }
static void bm_compare_xstring   (benchmark::State &state){ compare_bench(state, xstring<64>{"assets/models/terrain.obj"}, xstring<64>{"assets/models/terrain.obj"}); }
static void bm_compare_dstring   (benchmark::State &state){ compare_bench(state, dstring{"assets/models/terrain.obj"}, dstring{"assets/models/terrain.obj"}); }
static void bm_compare_kstring   (benchmark::State &state){
    static const char a[] = "assets/models/terrain.obj", b[] = "assets/models/terrain.obj";
    compare_bench(state, kstring{a}, kstring{b});
}
BENCHMARK(bm_compare_std_string);
BENCHMARK(bm_compare_xstring);
BENCHMARK(bm_compare_dstring);
BENCHMARK(bm_compare_kstring);



//=====================================================================================
//----TO STRING
//=====================================================================================
static void bm_to_string_std(benchmark::State &state){
    int32_t v = -123456;
    for(auto _ : state){
        std::string s = std::to_string(v);
        benchmark::DoNotOptimize(&s);
    }
}
static void bm_to_string_xstring(benchmark::State &state){
    int32_t v = -123456;
    for(auto _ : state){
        auto s = xstring<16>::to_string(v);
        benchmark::DoNotOptimize(&s);
    }
}
static void bm_to_string_dstring(benchmark::State &state){
    int32_t v = -123456;
    for(auto _ : state){
        auto s = dstring::to_string(v);
        benchmark::DoNotOptimize(&s);
    }
}
BENCHMARK(bm_to_string_std);
BENCHMARK(bm_to_string_xstring);
BENCHMARK(bm_to_string_dstring);
