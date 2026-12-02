//
// edera - tests for edera/array/hooks_array.h
//

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <numeric>
#include <type_traits>
#include <thread>
#include <vector>

#include "edera/array/hooks_array.h"

using edera::hooks_allocator;
using edera::hooks_array;



namespace {

    //records every destruction: a destructor called on memory never built
    //finds no magic value and is counted as wrong
    struct tracked
    {
        static constexpr uint32_t magic_value = 0xC0FFEEu;
        static int live;
        static int wrong_destructions;
        static int last_destroyed;

        uint32_t magic;
        int      value;

        tracked() : magic{magic_value}, value{0} { ++live; }
        explicit tracked(int v) : magic{magic_value}, value{v} { ++live; }
        tracked(const tracked &o) : magic{magic_value}, value{o.value} { ++live; }
        tracked& operator =(const tracked&) = default;
        ~tracked(){
            if (magic != magic_value){ ++wrong_destructions; return; }
            magic = 0;
            last_destroyed = value;
            --live;
        }

        static void reset(){ live = 0; wrong_destructions = 0; last_destroyed = -1; }
    };
    int tracked::live               = 0;
    int tracked::wrong_destructions = 0;
    int tracked::last_destroyed     = -1;

    //throws on the construction number fail_at (copy or default): tests exception safety
    struct thrower
    {
        static int live;
        static int built;
        static int fail_at;

        thrower()                { _build(); }
        thrower(const thrower &) { _build(); }
        thrower& operator =(const thrower&) = default;
        ~thrower(){ --live; }

        static void reset(int fail){ live = 0; built = 0; fail_at = fail; }

    private:
        void _build(){
            if (++built == fail_at) throw 1;
            ++live;
        }//()
    };
    int thrower::live    = 0;
    int thrower::built   = 0;
    int thrower::fail_at = 0;

}//{}

//test types hold no pointer to themselves: they opt in
template<> struct edera::is_trivially_relocatable<tracked> : std::true_type {};
template<> struct edera::is_trivially_relocatable<thrower> : std::true_type {};



//==============
//----DEFAULT
//==============
TEST(hooks_array, clear_without_reserve_is_safe)
{
    hooks_array<tracked> array;   //never reserved: no node
    EXPECT_FALSE(array.valid());
    array.clear();
}

//a struct with no constructor is built with braces, like in darray
TEST(hooks_array, emplace_builds_an_aggregate)
{
    struct vertex { float x, y, z; };

    hooks_allocator allocator;
    allocator.reserve(1);

    hooks_array<vertex> array;
    array.reserve(allocator, 2, 7);
    vertex &v = array.emplace(1.0f, 2.0f, 3.0f);

    EXPECT_EQ(v.z, 3.0f);
    EXPECT_EQ(&v, &array[0]);
    EXPECT_EQ(array.size(), 1u);
}

TEST(hooks_array, valid_after_hooking_a_node)
{
    hooks_allocator allocator;
    allocator.reserve(1);

    hooks_array<int> missing;
    missing.initialize_from_signature(allocator, 42);   //no node yet
    EXPECT_FALSE(missing.valid());

    hooks_array<int> owner;
    owner.reserve(allocator, 2, 42);
    EXPECT_TRUE(owner.valid());

    hooks_array<int> found;
    found.initialize_from_signature(allocator, 42);
    EXPECT_TRUE(found.valid());

    hooks_array<int> by_index;
    by_index.initialize_from_index(allocator, 0);
    EXPECT_TRUE(by_index.valid());
}



//==============
//----RESERVE
//==============
TEST(hooks_array, reserve_sets_node_index_and_signature)
{
    hooks_allocator allocator;
    allocator.reserve(3);
    hooks_array<int> a, b, c;
    a.reserve(allocator, 4, 10);
    b.reserve(allocator, 4, 20);
    c.reserve(allocator, 4, 30);

    for (size_t i = 0; i < 3; ++i){
        EXPECT_EQ(allocator.get_node(i)->get_id().index, i);
        EXPECT_EQ(allocator.get_node(i)->get_id().signature, 10u * (i + 1));
    }
}

//a second reserve() destroys the elements and reuses the same node
TEST(hooks_array, reserve_twice_reuses_the_node)
{
    tracked::reset();
    hooks_allocator allocator;
    allocator.reserve(2);
    {
        hooks_array<tracked> array;
        array.reserve(allocator, 4, 10);
        array.push(tracked{1});
        array.push(tracked{2});
        ASSERT_EQ(tracked::live, 2);

        array.reserve(allocator, 8, 20);
        EXPECT_EQ(tracked::live, 0);
        EXPECT_EQ(tracked::wrong_destructions, 0);
        EXPECT_EQ(allocator.size(), 1u);
        EXPECT_EQ(array.size(), 0u);
        EXPECT_EQ(array.capacity(), 8u);
        EXPECT_EQ(allocator.get_node(0)->get_id().index, 0u);
        EXPECT_EQ(allocator.get_node(0)->get_id().signature, 20u);

        array.push(tracked{3});
        EXPECT_EQ(array[0].value, 3);
        array.clear();
    }
    EXPECT_EQ(tracked::live, 0);
    EXPECT_EQ(tracked::wrong_destructions, 0);
}

//every node index must match the node position, also when threads reserve together
TEST(hooks_array, concurrent_reserve_gives_unique_node_index)
{
    constexpr size_t numof_threads     = 8;
    constexpr size_t arrays_per_thread = 500;

    hooks_allocator allocator;
    allocator.reserve(numof_threads * arrays_per_thread);

    std::atomic<bool> go{false};
    std::vector<std::thread> threads;
    for (size_t t = 0; t < numof_threads; ++t)
        threads.emplace_back([&go, &allocator, t](){
            while (!go.load()) std::this_thread::yield();
            for (size_t i = 0; i < arrays_per_thread; ++i){
                hooks_array<int> array;
                array.reserve(allocator, 1, uint32_t(t * arrays_per_thread + i + 1));
            }
        });
    go.store(true);
    for (std::thread &th : threads)
        th.join();

    ASSERT_EQ(allocator.size(), numof_threads * arrays_per_thread);
    for (size_t i = 0; i < allocator.size(); ++i)
        EXPECT_EQ(allocator.get_node(i)->get_id().index, i);
}



//==========
//----POP
//==========
TEST(hooks_array, pop_destroys_the_last_element)
{
    tracked::reset();
    hooks_allocator allocator;
    allocator.reserve(1);
    {
        hooks_array<tracked> array;
        array.reserve(allocator, 4, 1);
        array.push(tracked{1});
        array.push(tracked{2});
        array.push(tracked{3});
        ASSERT_EQ(tracked::live, 3);

        array.pop();
        EXPECT_EQ(tracked::wrong_destructions, 0);
        EXPECT_EQ(tracked::last_destroyed, 3);
        EXPECT_EQ(tracked::live, 2);
        ASSERT_EQ(array.size(), 2u);
        EXPECT_EQ(array[0].value, 1);
        EXPECT_EQ(array[1].value, 2);
        array.clear();
    }
    EXPECT_EQ(tracked::wrong_destructions, 0);
    EXPECT_EQ(tracked::live, 0);
}



//=============
//----HANDLE
//=============
//hooks_array is a handle: destroying one leaves the elements in the node
TEST(hooks_array, handles_share_the_node)
{
    tracked::reset();
    hooks_allocator allocator;
    allocator.reserve(1);

    hooks_array<tracked> owner;
    owner.reserve(allocator, 4, 7);
    owner.push(tracked{1});
    owner.push(tracked{2});
    {
        hooks_array<tracked> by_index;
        by_index.initialize_from_index(allocator, 0);
        hooks_array<tracked> by_signature;
        by_signature.initialize_from_signature(allocator, 7);
        hooks_array<tracked> copy = owner;

        EXPECT_EQ(by_index.size(), 2u);
        EXPECT_EQ(by_signature[1].value, 2);
        copy.push(tracked{3});
    }
    EXPECT_EQ(tracked::wrong_destructions, 0);
    EXPECT_EQ(tracked::live, 3);
    ASSERT_EQ(owner.size(), 3u);
    EXPECT_EQ(owner[2].value, 3);

    owner.clear();
    EXPECT_EQ(tracked::live, 0);
    EXPECT_EQ(tracked::wrong_destructions, 0);
}



//=========================
//----EXCEPTION SAFETY
//=========================
//a throwing constructor must not leave a counted, unbuilt element
TEST(hooks_array, throwing_push_and_insert_do_not_count)
{
    hooks_allocator allocator;
    allocator.reserve(1);
    hooks_array<thrower> array;
    array.reserve(allocator, 4, 1);

    thrower::reset(0);
    thrower value;                       //built 1
    array.push(value);                   //built 2
    ASSERT_EQ(array.size(), 1u);

    thrower::fail_at = 3;                //the next copy throws
    EXPECT_ANY_THROW(array.push(value));
    EXPECT_EQ(array.size(), 1u);

    thrower::fail_at = 4;                //the next default construction throws
    EXPECT_ANY_THROW(array.insert());
    EXPECT_EQ(array.size(), 1u);

    array.clear();                       //destroys only the built element
    EXPECT_EQ(thrower::live, 1);         //only value is left
}

TEST(hooks_array_death, push_and_insert_when_full)
{
    hooks_allocator allocator;
    allocator.reserve(1);
    hooks_array<int> array;
    array.reserve(allocator, 1, 1);
    array.push(1);
    EXPECT_DEATH(array.push(2),   "MEMORY ERROR");
    EXPECT_DEATH(array.insert(),  "MEMORY ERROR");
}



//===============
//----ITERATORS
//===============
static_assert(std::is_same<hooks_array<int>::iterator,       int*>::value,       "iterator is T*");
static_assert(std::is_same<hooks_array<int>::const_iterator, const int*>::value, "const_iterator is const T*");

TEST(hooks_array, iterators_and_data)
{
    hooks_allocator allocator;
    allocator.reserve(1);
    hooks_array<int> array;
    array.reserve(allocator, 8, 1);
    for (int i = 1; i <= 4; ++i)
        array.push(i);

    int *_new = array.insert();          //value-initialized
    EXPECT_EQ(*_new, 0);
    EXPECT_EQ(_new, array.data() + 4);
    *_new = 5;

    int sum = 0;
    for (int &x : array)                 //range-for, writable
        sum += x++;
    EXPECT_EQ(sum, 15);

    const hooks_array<int> &_view = array;
    EXPECT_EQ(std::accumulate(_view.begin(), _view.end(), 0), 20);
    EXPECT_EQ(_view.end() - _view.begin(), 5);
    EXPECT_EQ(*std::max_element(array.begin(), array.end()), 6);

    array.data()[0] = 100;
    EXPECT_EQ(_view[0], 100);
}



//=============
//----EMPLACE
//=============
TEST(hooks_array, emplace_builds_in_place)
{
    struct point
    {
        int x, y;
        point(int px, int py) : x{px}, y{py} {}
    };

    hooks_allocator allocator;
    allocator.reserve(1);
    hooks_array<point> array;
    array.reserve(allocator, 2, 1);

    point &_p = array.emplace(3, 4);
    EXPECT_EQ(&_p, array.data());
    EXPECT_EQ(array.size(), 1u);
    EXPECT_EQ(array[0].x, 3);
    EXPECT_EQ(array[0].y, 4);
}

TEST(hooks_array, throwing_emplace_does_not_count)
{
    hooks_allocator allocator;
    allocator.reserve(1);
    hooks_array<thrower> array;
    array.reserve(allocator, 2, 1);

    thrower::reset(1);                   //the first construction throws
    EXPECT_ANY_THROW(array.emplace());
    EXPECT_EQ(array.size(), 0u);
}

//a lookup by signature while other threads reserve: TSan must find no race
TEST(hooks_array, find_by_signature_while_reserving)
{
    constexpr size_t numof_nodes = 2000;
    hooks_allocator allocator;
    allocator.reserve(numof_nodes);

    std::atomic<bool> done{false};
    std::thread writer([&](){
        for (size_t i = 0; i < numof_nodes; ++i){
            hooks_array<int> array;
            array.reserve(allocator, 1, uint32_t(i + 1));
        }
        done.store(true);
    });
    size_t found = 0;
    while (!done.load()){
        hooks_array<int> array;
        array.initialize_from_signature(allocator, 1);
        found += array.valid() ? 1 : 0;
    }
    writer.join();

    hooks_array<int> last;
    last.initialize_from_signature(allocator, uint32_t(numof_nodes));
    EXPECT_TRUE(last.valid());
    (void)found;
}
