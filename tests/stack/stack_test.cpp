//
// edera - tests for edera/stack/fix_stack.h and edera/stack/dyn_stack.h
//

#include <gtest/gtest.h>

#include <string>
#include <mutex>
#include <thread>

#include "edera/stack/fix_stack.h"
#include "edera/stack/dyn_stack.h"

using edera::xstack;
using edera::dstack;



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

}//{}



//=====================================================================================
//----XSTACK
//=====================================================================================
TEST(xstack, lifo_order)
{
    xstack<int, 4> s;
    EXPECT_TRUE(s.empty());
    EXPECT_EQ(s.capacity(), 4u);
    s.push(1); s.push(2); s.push(3);
    EXPECT_EQ(s.size(), 3u);
    EXPECT_EQ(s.top(), 3);
    s.pop();
    EXPECT_EQ(s.top(), 2);
    s.top() = 20;
    EXPECT_EQ(s.top(), 20);
    s.push(4); s.push(5);
    EXPECT_TRUE(s.full());
}

TEST(xstack, no_default_constructor_and_single_destruction)
{
    tracked::reset();
    {
        xstack<tracked, 8> s;             //tracked has no default constructor
        EXPECT_EQ(tracked::constructed, 0);
        s.emplace(1);
        s.push(tracked{2});
        s.emplace(3);
        s.pop();                          //destroys the top (3), not the slot past it
        EXPECT_EQ(s.top().value, 2);
        EXPECT_EQ(tracked::destroyed, 2); //the temporary tracked{2} + popped 3
    }
    EXPECT_EQ(tracked::constructed, tracked::destroyed);
}

TEST(xstack, strings_no_double_free)
{
    xstack<std::string, 4> s;
    s.push(std::string(100, 'a'));
    s.push(std::string(100, 'b'));
    s.pop();
    EXPECT_EQ(s.top(), std::string(100, 'a'));
}

TEST(xstack, copy_and_assign)
{
    xstack<std::string, 4> a;
    a.push("x"); a.push("y");
    xstack<std::string, 4> b{a};
    EXPECT_EQ(b.size(), 2u);
    EXPECT_EQ(b.top(), "y");

    xstack<std::string, 4> c;
    c.push("old"); c.push("old2"); c.push("old3");
    c = a;
    EXPECT_EQ(c.size(), 2u);
    EXPECT_EQ(c.top(), "y");
}

TEST(xstack, pop_empty_does_nothing)
{
    xstack<int, 2> s;
    s.pop();
    EXPECT_TRUE(s.empty());
}

TEST(xstackDeathTest, top_empty_aborts)
{
    xstack<int, 2> s;
    EXPECT_DEATH((void)s.top(), "");
}

TEST(xstackDeathTest, push_full_aborts)
{
    xstack<int, 1> s;
    s.push(1);
    EXPECT_DEATH(s.push(2), "");
}



//=====================================================================================
//----DSTACK
//=====================================================================================
TEST(dstack, lifo_order)
{
    dstack<int> s{4};
    EXPECT_EQ(s.capacity(), 4u);
    s.push(1); s.push(2); s.push(3);
    EXPECT_EQ(s.size(), 3u);
    EXPECT_EQ(s.top(), 3);            //top() returns T&, not an iterator
    s.pop();
    EXPECT_EQ(s.top(), 2);
    const dstack<int> &cs = s;
    EXPECT_EQ(cs.top(), 2);           //const top()
}

TEST(dstack, copy_is_deep_and_destroys_once)
{
    tracked::reset();
    {
        dstack<tracked> a{4};
        a.emplace(1); a.emplace(2);
        dstack<tracked> b{a};         //element by element: every object destroyed once
        b.top().value = 20;
        EXPECT_EQ(a.top().value, 2);

        dstack<tracked> c{4};
        c.emplace(9);
        c = a;                        //old element of c must be destroyed
        EXPECT_EQ(c.top().value, 2);
        EXPECT_EQ(c.size(), 2u);
    }
    EXPECT_EQ(tracked::constructed, tracked::destroyed);
}

TEST(dstack, move_destroys_old_elements)
{
    tracked::reset();
    {
        dstack<tracked> a{2};
        a.emplace(1);
        dstack<tracked> b{2};
        b.emplace(7);
        b = std::move(a);             //b's old element was leaked (never destroyed)
        EXPECT_EQ(b.top().value, 1);
        dstack<tracked> c{std::move(b)};
        EXPECT_EQ(c.size(), 1u);
    }
    EXPECT_EQ(tracked::constructed, tracked::destroyed);
}

TEST(dstack, strings_and_expand)
{
    dstack<std::string> s{1};
    s.push(std::string(100, 'a'));
    s.push_expand(std::string(100, 'b'));
    s.emplace_expand(100, 'c');
    EXPECT_EQ(s.size(), 3u);
    EXPECT_EQ(s.top(), std::string(100, 'c'));
    s.clear();
    EXPECT_TRUE(s.empty());
    s.pop();
    EXPECT_TRUE(s.empty());
}

TEST(dstackDeathTest, top_empty_aborts)
{
    dstack<int> s{2};
    EXPECT_DEATH((void)s.top(), "");
}

TEST(dstackDeathTest, push_full_aborts)
{
    dstack<int> s{1};
    s.push(1);
    EXPECT_DEATH(s.push(2), "");
}



//=====================================================================================
//----THREADS: separate stacks are independent (no shared state)
//=====================================================================================
TEST(stack_threads, separate_stacks_in_parallel)
{
    //a lambda on purpose: the containers are first instantiated here (operator= must compile in a lambda)
    auto work = []{
        dstack<std::string> d{64};
        xstack<std::string, 64> x;
        for(int i = 0; i < 64; ++i){ d.push(std::to_string(i)); x.push(std::to_string(i)); }
        for(int i = 0; i < 64; ++i){ d.pop(); x.pop(); }
        EXPECT_TRUE(d.empty());
        EXPECT_TRUE(x.empty());
    };
    std::thread t1{work}, t2{work};
    t1.join(); t2.join();
}


//=====================================================================================
//----THREADS: one shared stack, protected by an external lock (the documented use)
//=====================================================================================
namespace {
    //two threads push and pop on the same stack: every pushed element is popped once
    template <typename S>
    void shared_push_pop(S &s){
        std::mutex m;
        auto work = [&]{
            for(int i = 0; i < 2000; ++i){
                std::lock_guard<std::mutex> lock{m};
                if(!s.full())
                    s.push(std::to_string(i));
                if(i % 2 == 0 && !s.empty()){
                    EXPECT_FALSE(s.top().empty());
                    s.pop();
                }
            }
        };
        std::thread t1{work}, t2{work};
        t1.join(); t2.join();
        s.clear();
        EXPECT_TRUE(s.empty());
    }
}//{}

TEST(stack_threads, shared_dstack_with_external_lock)
{
    dstack<std::string> s{64};
    shared_push_pop(s);
}

TEST(stack_threads, shared_xstack_with_external_lock)
{
    xstack<std::string, 64> s;
    shared_push_pop(s);
}
