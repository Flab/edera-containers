//
// edera - thread-safety tests for blocks_allocator, hooks_allocator and pool_allocator
// run them also with -DEDERA_SANITIZE_THREAD=ON (ThreadSanitizer)
//

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <set>
#include <thread>
#include <vector>

#include "edera/allocators/blocks_allocator.h"
#include "edera/allocators/hooks_allocator.h"
#include "edera/allocators/pool_allocator.h"
#include "edera/array/sub_array.h"

using edera::blocks_allocator;
using edera::hooks_allocator;
using node = edera::hooks_allocator::node;



namespace {
    constexpr size_t numof_threads = 8;

    //starts all the threads together, to maximize the contention
    template <typename F>
    void run_together(F _work)
    {
        std::atomic<bool> go{false};
        std::vector<std::thread> threads;
        for (size_t t = 0; t < numof_threads; ++t)
            threads.emplace_back([&go, &_work, t](){
                while (!go.load()) std::this_thread::yield();
                _work(t);
            });
        go.store(true);
        for (std::thread &th : threads)
            th.join();
    }
}



//=======================
//----BLOCKS ALLOCATOR
//=======================
TEST(blocks_allocator_threads, concurrent_allocate_block_no_overlap)
{
    constexpr size_t blocks_per_thread = 200;
    constexpr size_t block_size        = 16;

    blocks_allocator b;
    b.reserve(numof_threads * blocks_per_thread * block_size);

    std::vector<std::vector<blocks_allocator::block_info>> blocks(numof_threads);
    run_together([&](size_t t){
        for (size_t i = 0; i < blocks_per_thread; ++i) {
            blocks_allocator::block_info blk = b.allocate_block(block_size);
            *static_cast<size_t*>(blk.data()) = t;   //each thread marks its own blocks
            blocks[t].push_back(blk);
        }
    });

    //every block has a distinct, non overlapping range and keeps its owner mark
    std::vector<size_t> offsets;
    for (size_t t = 0; t < numof_threads; ++t)
        for (blocks_allocator::block_info &blk : blocks[t]) {
            EXPECT_EQ(*static_cast<size_t*>(blk.data()), t);
            offsets.push_back(blk.offset);
        }
    std::sort(offsets.begin(), offsets.end());
    for (size_t i = 1; i < offsets.size(); ++i)
        EXPECT_GE(offsets[i], offsets[i - 1] + block_size);

    EXPECT_EQ(b.offset(), b.capacity());   //the buffer is filled exactly
}

TEST(blocks_allocator_threads, concurrent_queries_while_allocating)
{
    blocks_allocator b;
    b.reserve(numof_threads * 100 * 16);

    run_together([&](size_t t){
        for (size_t i = 0; i < 100; ++i) {
            if (t % 2 == 0)
                b.allocate_block(16);
            else
                EXPECT_LE(b.offset(), b.capacity());
        }
    });
}

TEST(blocks_allocator_threads, expand_waits_for_shared_access)
{
    blocks_allocator b;
    b.reserve(64);

    std::atomic<bool> expanded{false};
    std::thread writer;
    {
        auto guard = b.shared_access();
        writer = std::thread([&](){
            b.expand(64);
            expanded.store(true);
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        EXPECT_FALSE(expanded.load());     //blocked while the guard lives
    }
    writer.join();
    EXPECT_TRUE(expanded.load());
    EXPECT_EQ(b.capacity(), 128u);
}

TEST(blocks_allocator_threads, reserve_waits_for_shared_access)
{
    blocks_allocator b;
    b.reserve(64);

    std::atomic<bool> reserved{false};
    std::thread writer;
    {
        auto guard = b.shared_access();
        writer = std::thread([&](){
            b.reserve(256);
            reserved.store(true);
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        EXPECT_FALSE(reserved.load());     //blocked while the guard lives
    }
    writer.join();
    EXPECT_TRUE(reserved.load());
    EXPECT_EQ(b.capacity(), 256u);
}

TEST(blocks_allocator_threads, readers_with_shared_access_survive_concurrent_expand)
{
    constexpr size_t numof_elements = 1024;
    constexpr size_t rounds         = 200;

    blocks_allocator b;
    b.reserve(edera::sub_array<size_t>::calculate_array_size(numof_elements));
    edera::sub_array<size_t> a;
    a.reserve(b, numof_elements);
    for (size_t i = 0; i < numof_elements; ++i)
        a.push(i);
    const size_t expected = numof_elements * (numof_elements - 1) / 2;

    //thread 0 expands the buffer (moves it), the others read the array under shared_access
    run_together([&](size_t t){
        for (size_t r = 0; r < rounds; ++r) {
            if (t == 0) {
                b.expand(64);
            }
            else {
                auto guard = b.shared_access();
                size_t sum = 0;
                for (size_t x : a)
                    sum += x;
                EXPECT_EQ(sum, expected);
            }
        }
    });
    EXPECT_EQ(b.capacity(), edera::sub_array<size_t>::calculate_array_size(numof_elements) + rounds * 64);
}



//=======================
//----HOOK ALLOCATOR
//=======================
TEST(hooks_allocator_threads, concurrent_allocate_unique_nodes)
{
    constexpr size_t nodes_per_thread = 50;

    hooks_allocator h;
    h.reserve(numof_threads * nodes_per_thread);

    std::vector<std::vector<node*>> nodes(numof_threads);
    run_together([&](size_t t){
        for (size_t i = 0; i < nodes_per_thread; ++i) {
            node *_n = h.allocate();
            uint32_t signature = uint32_t(1 + t * nodes_per_thread + i);   //unique, never 0
            _n->reserve(node::id_t(signature, i), 4, sizeof(int));          //the node belongs to this thread
            nodes[t].push_back(_n);
        }
    });

    EXPECT_TRUE(h.full());
    EXPECT_EQ(h.size(), numof_threads * nodes_per_thread);

    std::set<node*> unique;
    for (size_t t = 0; t < numof_threads; ++t)
        for (node *_n : nodes[t])
            unique.insert(_n);
    EXPECT_EQ(unique.size(), numof_threads * nodes_per_thread);

    //after the ids are set, every node can be found by its signature
    for (size_t t = 0; t < numof_threads; ++t)
        for (node *_n : nodes[t])
            EXPECT_EQ(h.find_node(_n->get_id().signature), _n);
}

TEST(hooks_allocator_threads, concurrent_queries_while_allocating)
{
    hooks_allocator h;
    h.reserve(numof_threads * 50);

    run_together([&](size_t t){
        for (size_t i = 0; i < 50; ++i) {
            if (t % 2 == 0)
                h.allocate();
            else
                EXPECT_LE(h.size(), h.capacity());
        }
    });
}



//=======================
//----POOL ALLOCATOR
//=======================
//writers take and give back slots (deallocate by pointer) while readers ask size, empty,
//is_allocated and memory_log: every function documented thread-safe, no external lock
TEST(pool_allocator_threads, slots_and_info_from_many_threads)
{
    using edera::pool_allocator;
    const size_t per_thread = 32;
    const pool_allocator::region_layout layouts[] = {pool_allocator::layout<uint64_t>(numof_threads * per_thread)};
    pool_allocator p;
    p.reserve(layouts, 1);

    std::atomic<size_t> writers_done{0};
    run_together([&](size_t t){
        if(t % 2 == 0){   //writer
            std::vector<uint64_t*> mine;
            for(int r = 0; r < 200; ++r){
                for(size_t i = 0; i < per_thread; ++i){
                    uint64_t *_slot = static_cast<uint64_t*>(p.allocate(0));
                    *_slot = t;                                  //the slot is only ours
                    mine.push_back(_slot);
                }
                for(uint64_t *_slot : mine){
                    EXPECT_EQ(*_slot, t);
                    p.deallocate(0, _slot);
                }
                mine.clear();
            }
            ++writers_done;
        }else{            //reader
            while(writers_done < numof_threads / 2){
                EXPECT_LE(p.size(0), numof_threads * per_thread);
                (void)p.empty();
                (void)p.is_allocated(0, t);
                p.memory_log("/dev/null");
            }
        }
    });
    EXPECT_TRUE(p.empty());
}
