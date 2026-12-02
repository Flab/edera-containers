//
// edera - tests for edera/queue/fix_queue.h and edera/queue/dyn_queue.h
//

#include <gtest/gtest.h>

#include <string>
#include <mutex>
#include <thread>

#include "edera/queue/fix_queue.h"
#include "edera/queue/dyn_queue.h"

using edera::xqueue;
using edera::dqueue;



namespace {

    //counts constructions and destructions: every built object must be destroyed exactly once
    struct tracked
    {
        static int constructed;
        static int destroyed;

        int value;

        explicit tracked(int v) : value{v} { ++constructed; }
        tracked(const tracked &o) : value{o.value} { ++constructed; }
        tracked(tracked &&o)noexcept : value{o.value} { ++constructed; }
        tracked& operator =(const tracked&) = default;
        ~tracked(){ ++destroyed; }

        static void reset(){ constructed = 0; destroyed = 0; }
    };
    int tracked::constructed = 0;
    int tracked::destroyed   = 0;

    struct alignas(64) wide { int v; };

}//{}



//=====================================================================================
//----XQUEUE
//=====================================================================================
TEST(xqueue, fifo_order)
{
    xqueue<int, 4> q;
    EXPECT_TRUE(q.empty());
    EXPECT_FALSE(q.full());
    q.push(1); q.push(2); q.push(3);
    EXPECT_EQ(q.front(), 1);          //first in, first out
    EXPECT_EQ(q.back(), 3);
    q.pop();
    EXPECT_EQ(q.front(), 2);
    EXPECT_EQ(q.size(), 2u);
}

TEST(xqueue, ring_reuses_freed_slots)
{
    xqueue<int, 3> q;
    for(int round = 0; round < 10; ++round){   //wraps around many times, never full
        q.push(round);
        q.push(round + 100);
        EXPECT_EQ(q.front(), round);
        EXPECT_EQ(q.back(), round + 100);
        q.pop(); q.pop();
    }
    q.push(1); q.push(2); q.push(3);
    EXPECT_TRUE(q.full());
    q.pop();
    q.push(4);                        //slot freed by pop is reused
    EXPECT_EQ(q.front(), 2);
    EXPECT_EQ(q.back(), 4);
}

TEST(xqueue, no_default_constructor_and_single_destruction)
{
    tracked::reset();
    {
        xqueue<tracked, 4> q;         //tracked has no default constructor
        EXPECT_EQ(tracked::constructed, 0);
        q.emplace(1); q.emplace(2); q.emplace(3);
        q.pop(); q.emplace(4); q.emplace(5);   //wrapped
        xqueue<tracked, 4> c{q};
        EXPECT_EQ(c.front().value, 2);
        EXPECT_EQ(c.back().value, 5);
        xqueue<tracked, 4> m{std::move(c)};
        EXPECT_TRUE(c.empty());
        EXPECT_EQ(m.size(), 4u);
        q = m;
        q = std::move(m);
        EXPECT_EQ(q.front().value, 2);
    }
    EXPECT_EQ(tracked::constructed, tracked::destroyed);
}

TEST(xqueue, strings_no_double_free)
{
    xqueue<std::string, 2> q;
    q.push(std::string(100, 'a'));
    q.push(std::string(100, 'b'));
    q.pop();
    q.push(std::string(100, 'c'));
    EXPECT_EQ(q.front(), std::string(100, 'b'));
    xqueue<std::string, 2> c;
    c.push("old");
    c = q;
    EXPECT_EQ(c.back(), std::string(100, 'c'));
}

TEST(xqueue, over_aligned)
{
    xqueue<wide, 3> q;
    for(int i = 0; i < 3; ++i){
        wide &w = q.emplace(wide{i});
        EXPECT_EQ(reinterpret_cast<uintptr_t>(&w) % 64, 0u);
    }
}

TEST(xqueue, wraps_many_times_without_emptying)
{
    xqueue<int, 3> q;                 //the head must wrap, it is never reset by an empty queue
    q.push(0);
    for(int i = 1; i < 100; ++i){
        q.push(i);
        EXPECT_EQ(q.front(), i - 1);
        q.pop();
        EXPECT_EQ(q.front(), i);
    }
}

TEST(xqueueDeathTest, front_empty_aborts)
{
    xqueue<int, 2> q;
    EXPECT_DEATH((void)q.front(), "");
    EXPECT_DEATH((void)q.back(), "");
}

TEST(xqueueDeathTest, push_full_aborts)
{
    xqueue<int, 1> q;
    q.push(1);
    EXPECT_DEATH(q.push(2), "");
}



//=====================================================================================
//----DQUEUE
//=====================================================================================
TEST(dqueue, fifo_and_ring)
{
    dqueue<int> q{3};
    EXPECT_EQ(q.capacity(), 3u);
    q.push(1); q.push(2); q.push(3);
    EXPECT_TRUE(q.full());
    q.pop();
    q.push(4);                        //reuses the slot freed by pop()
    EXPECT_EQ(q.front(), 2);
    EXPECT_EQ(q.back(), 4);
    q.pop(); q.pop(); q.pop();
    EXPECT_TRUE(q.empty());
    q.pop();                          //empty: nothing
    EXPECT_TRUE(q.empty());
}

TEST(dqueue, expand_keeps_order_when_wrapped)
{
    dqueue<std::string> q{3};
    q.push("a"); q.push("b"); q.push("c");
    q.pop(); q.push("d");             //wrapped: b c d
    q.push_expand("e");               //full -> x2
    EXPECT_EQ(q.capacity(), 6u);
    const char *expected[] = {"b", "c", "d", "e"};
    for(const char *e : expected){
        EXPECT_EQ(q.front(), e);
        q.pop();
    }
    EXPECT_TRUE(q.empty());
}

TEST(dqueue, wraps_many_times_without_emptying)
{
    dqueue<int> q{3};                 //the head must wrap, it is never reset by an empty queue
    q.push(0);
    for(int i = 1; i < 100; ++i){
        q.push(i);
        EXPECT_EQ(q.front(), i - 1);
        q.pop();
        EXPECT_EQ(q.front(), i);
    }
}

TEST(dqueue, never_reserved)
{
    dqueue<int> q;
    EXPECT_TRUE(q.empty());
    EXPECT_TRUE(q.full());
    q.emplace_expand(7);              //0 -> 1
    EXPECT_EQ(q.front(), 7);
}

TEST(dqueue, copy_move_and_lifetime)
{
    tracked::reset();
    {
        dqueue<tracked> a{3};
        a.emplace(1); a.emplace(2); a.emplace(3);
        a.pop(); a.emplace(4);        //wrapped: 2 3 4
        dqueue<tracked> b{a};         //element by element: every object destroyed once
        b.front().value = 20;
        EXPECT_EQ(a.front().value, 2);
        EXPECT_EQ(b.back().value, 4);

        dqueue<tracked> c{2};
        c.emplace(9);
        c = a;                        //old element of c destroyed
        EXPECT_EQ(c.size(), 3u);

        dqueue<tracked> d{std::move(c)};
        EXPECT_EQ(c.capacity(), 0u);
        b = std::move(d);             //b's old elements destroyed
        EXPECT_EQ(b.front().value, 2);

        b.reserve(5);                 //destroys every element
        EXPECT_TRUE(b.empty());

        a.push_expand(tracked{5});
        EXPECT_EQ(a.size(), 4u);
        EXPECT_EQ(a.front().value, 2);
    }
    EXPECT_EQ(tracked::constructed, tracked::destroyed);
}

TEST(dqueue, emplace_expand_from_own_element)
{
    dqueue<std::string> q{1};
    q.push(std::string(100, 'x'));
    q.emplace_expand(q.front());      //argument lives in the buffer that expand() moves
    EXPECT_EQ(q.back(), std::string(100, 'x'));
}

TEST(dqueue, over_aligned)
{
    dqueue<wide> q{3};
    for(int i = 0; i < 3; ++i){
        wide &w = q.emplace(wide{i});
        EXPECT_EQ(reinterpret_cast<uintptr_t>(&w) % 64, 0u);
    }
}

TEST(dqueueDeathTest, front_empty_aborts)
{
    dqueue<int> q{2};
    EXPECT_DEATH((void)q.front(), "");
    EXPECT_DEATH((void)q.back(), "");
}

TEST(dqueueDeathTest, push_full_aborts)
{
    dqueue<int> q{1};
    q.push(1);
    EXPECT_DEATH(q.push(2), "");
    dqueue<int> never;
    EXPECT_DEATH(never.push(1), "");
}

TEST(dqueueDeathTest, reserve_zero_aborts)
{
    dqueue<int> q;
    EXPECT_DEATH(q.reserve(0), "");
}



//=====================================================================================
//----THREADS: separate queues are independent (no shared state)
//=====================================================================================
TEST(queue_threads, separate_queues_in_parallel)
{
    auto work = []{
        dqueue<std::string> d{8};
        xqueue<std::string, 8> x;
        for(int i = 0; i < 1000; ++i){   //wraps around many times
            d.push(std::to_string(i)); x.push(std::to_string(i));
            EXPECT_EQ(d.front(), std::to_string(i));
            EXPECT_EQ(x.front(), std::to_string(i));
            d.pop(); x.pop();
        }
    };
    std::thread t1{work}, t2{work};
    t1.join(); t2.join();
}


//=====================================================================================
//----THREADS: one shared queue, protected by an external lock (the documented use)
//=====================================================================================
namespace {
    //producer pushes 0..n-1, consumer pops them: FIFO order must hold across threads
    template <typename Q>
    void producer_consumer(Q &q){
        constexpr int n = 2000;
        std::mutex m;
        std::thread producer{[&]{
            for(int i = 0; i < n; ){
                std::lock_guard<std::mutex> lock{m};
                if(!q.full()){ q.push(std::to_string(i)); ++i; }
            }
        }};
        std::thread consumer{[&]{
            for(int i = 0; i < n; ){
                std::lock_guard<std::mutex> lock{m};
                if(!q.empty()){ EXPECT_EQ(q.front(), std::to_string(i)); q.pop(); ++i; }
            }
        }};
        producer.join(); consumer.join();
        EXPECT_TRUE(q.empty());
    }
}//{}

TEST(queue_threads, shared_dqueue_with_external_lock)
{
    dqueue<std::string> q{8};
    producer_consumer(q);
}

TEST(queue_threads, shared_xqueue_with_external_lock)
{
    xqueue<std::string, 8> q;
    producer_consumer(q);
}
