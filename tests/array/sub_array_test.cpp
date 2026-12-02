//
// edera - tests for edera/array/sub_array.h
//

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <numeric>
#include <string>
#include <type_traits>

#include "edera/array/sub_array.h"

using edera::blocks_allocator;
using edera::sub_array;



namespace {

    //counts live objects: every built object must be destroyed exactly once
    struct tracked
    {
        static int live;

        int value;

        tracked() : value{0} { ++live; }
        explicit tracked(int v) : value{v} { ++live; }
        tracked(const tracked &o) : value{o.value} { ++live; }
        tracked& operator =(const tracked&) = default;
        ~tracked(){ --live; }
    };
    int tracked::live = 0;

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

    //owns a heap buffer and points nowhere into itself: relocatable, not trivially copyable
    struct heap_text
    {
        char  *data {nullptr};
        size_t size {0};

        heap_text(size_t n, char c) : data{new char[n]}, size{n} { std::memset(data, c, n); }
        explicit heap_text(const char *str) : heap_text(std::strlen(str), 0) { std::memcpy(data, str, size); }
        heap_text(const heap_text &o) : heap_text(o.size, 0) { std::memcpy(data, o.data, size); }
        heap_text(heap_text &&o)noexcept : data{o.data}, size{o.size} { o.data = nullptr; o.size = 0; }
        heap_text& operator =(const heap_text&) = delete;
        ~heap_text(){ delete[] data; }

        bool equals(const char *str)const{ return size == std::strlen(str) && std::memcmp(data, str, size) == 0; }
    };

}//{}

//test types hold no pointer to themselves: they opt in
template<> struct edera::is_trivially_relocatable<tracked>   : std::true_type {};
template<> struct edera::is_trivially_relocatable<thrower>   : std::true_type {};
template<> struct edera::is_trivially_relocatable<heap_text> : std::true_type {};

//default: trivially copyable types only
static_assert( edera::is_trivially_relocatable<int>::value,         "trivially copyable: relocatable");
static_assert(!edera::is_trivially_relocatable<std::string>::value, "std::string: not relocatable by default");
static_assert( edera::is_trivially_relocatable<heap_text>::value,   "opt in by specialization");



//no copy: a copy would share the block and destroy its elements twice
static_assert(!std::is_copy_constructible<sub_array<int>>::value, "sub_array must not be copyable");
static_assert(!std::is_copy_assignable<sub_array<int>>::value,    "sub_array must not be copy assignable");
//usable at compile time, e.g. to size a reserve
static_assert(sub_array<int>::calculate_array_size(3) == 3 * sizeof(int), "calculate_array_size must be constexpr");



//=======================
//----SIZE
//=======================
TEST(sub_array, calculate_array_size_is_bytes)
{
    EXPECT_EQ(sub_array<uint64_t>::calculate_array_size(3), 3 * sizeof(uint64_t));
    //beyond 32 bit: no wrap
    EXPECT_EQ(sub_array<uint64_t>::calculate_array_size(size_t(1) << 32), (size_t(1) << 32) * sizeof(uint64_t));
}//()

TEST(sub_array_death, calculate_array_size_overflow_asserts)
{
    EXPECT_DEATH(sub_array<uint64_t>::calculate_array_size(SIZE_MAX / 2), "MEMORY ERROR");
}//()



//=======================
//----RESERVE
//=======================
TEST(sub_array, reserve_and_init_allocates_bytes_not_elements)
{
    blocks_allocator alloc;
    alloc.reserve(1024);

    sub_array<uint64_t> a;
    a.reserve_and_init(alloc, 8);

    EXPECT_EQ(a.size(), 8u);
    EXPECT_EQ(a.capacity(), 8u);
    EXPECT_EQ(a.capacity_byte(), 8 * sizeof(uint64_t));
    for (size_t i = 0; i < a.size(); ++i)
        EXPECT_EQ(a[i], 0u);
}//()

TEST(sub_array, reserve_then_push_fills_capacity)
{
    blocks_allocator alloc;
    alloc.reserve(1024);

    sub_array<uint64_t> a;
    a.reserve(alloc, 4);
    for (uint64_t i = 0; i < 4; ++i)
        a.push(i);

    EXPECT_EQ(a.size(), 4u);
    for (size_t i = 0; i < a.size(); ++i)
        EXPECT_EQ(a[i], i);
}//()



//=======================
//----BOUNDS
//=======================
TEST(sub_array_death, push_past_capacity_asserts)
{
    blocks_allocator alloc;
    alloc.reserve(1024);

    sub_array<uint64_t> a;
    a.reserve(alloc, 2);
    a.push(1);
    a.push(2);
    EXPECT_DEATH(a.push(3), "MEMORY ERROR");
}//()

TEST(sub_array_death, push_partial_element_asserts)
{
    blocks_allocator alloc;
    alloc.reserve(1024);

    //10 bytes hold 2 whole uint32_t: the 3rd starts at offset 8 (< 10) but does not fit
    sub_array<uint32_t> a;
    a.set_block(alloc.allocate_block(10));
    a.push(1);
    a.push(2);
    EXPECT_DEATH(a.push(3), "MEMORY ERROR");
}//()

TEST(sub_array, at_allows_end_position)
{
    blocks_allocator alloc;
    alloc.reserve(1024);

    sub_array<uint64_t> a;
    a.reserve_and_init(alloc, 3);
    const sub_array<uint64_t> &c = a;

    EXPECT_TRUE(a.at(3) == a.end());
    EXPECT_TRUE(c.at(3) == c.end());
    EXPECT_TRUE(a.at(0) == a.begin());
}//()

TEST(sub_array_death, index_out_of_range_asserts)
{
    blocks_allocator alloc;
    alloc.reserve(1024);

    sub_array<uint64_t> a;
    a.reserve(alloc, 4);      //capacity 4, size 1: only index 0 is live
    a.push(7);
    const sub_array<uint64_t> &c = a;

    EXPECT_DEATH(a[1], "MEMORY ERROR");
    EXPECT_DEATH(c[1], "MEMORY ERROR");
    EXPECT_DEATH(a.at(2), "MEMORY ERROR");
    EXPECT_DEATH(c.at(2), "MEMORY ERROR");
}//()



//=======================
//----BLOCK REPLACEMENT
//=======================
TEST(sub_array, never_reserved_array_destroys_cleanly)
{
    sub_array<tracked> a;
    EXPECT_EQ(a.size(), 0u);
}//()

TEST(sub_array, set_block_destroys_old_elements)
{
    blocks_allocator alloc;
    alloc.reserve(1024);
    tracked::live = 0;
    {
        sub_array<tracked> a;
        a.reserve(alloc, 4);
        a.push(tracked{1});
        a.push(tracked{2});
        EXPECT_EQ(tracked::live, 2);

        a.set_block(alloc.allocate_block(4 * sizeof(tracked)));
        EXPECT_EQ(tracked::live, 0);
        EXPECT_EQ(a.size(), 0u);
    }
    EXPECT_EQ(tracked::live, 0);
}//()

TEST(sub_array, pop_destroys_last_and_full_tracks_capacity)
{
    blocks_allocator alloc;
    alloc.reserve(1024);
    tracked::live = 0;
    {
        sub_array<tracked> a;
        a.reserve(alloc, 2);
        a.pop();                          //empty: nothing
        EXPECT_FALSE(a.full());
        a.push(tracked{1});
        a.push(tracked{2});
        EXPECT_TRUE(a.full());
        EXPECT_EQ(tracked::live, 2);

        a.pop();
        EXPECT_EQ(tracked::live, 1);
        EXPECT_EQ(a.size(), 1u);
        EXPECT_EQ(a[0].value, 1);
        EXPECT_FALSE(a.full());
    }
    EXPECT_EQ(tracked::live, 0);
}//()

TEST(sub_array, reserve_destroys_old_elements)
{
    blocks_allocator alloc;
    alloc.reserve(1024);
    tracked::live = 0;
    {
        sub_array<tracked> a;
        a.reserve_and_init(alloc, 3);
        EXPECT_EQ(tracked::live, 3);

        a.reserve(alloc, 2);
        EXPECT_EQ(tracked::live, 0);

        a.reserve_and_init(alloc, 2);
        EXPECT_EQ(tracked::live, 2);

        a.reserve_and_init(alloc, 1);
        EXPECT_EQ(tracked::live, 1);
    }
    EXPECT_EQ(tracked::live, 0);
}//()



//=======================
//----EXCEPTION SAFETY
//=======================
TEST(sub_array, push_throwing_ctor_leaves_size_unchanged)
{
    blocks_allocator alloc;
    alloc.reserve(1024);
    thrower::reset(0);
    {
        sub_array<thrower> a;
        a.reserve(alloc, 4);
        thrower t;                      //built 1
        a.push(t);                      //built 2
        thrower::fail_at = 3;
        EXPECT_ANY_THROW(a.push(t));    //built 3 throws
        EXPECT_EQ(a.size(), 1u);
        EXPECT_EQ(thrower::live, 2);
    }
    EXPECT_EQ(thrower::live, 0);        //no destructor on the unbuilt slot
}//()

TEST(sub_array, reserve_and_init_throwing_ctor_keeps_built_elements)
{
    blocks_allocator alloc;
    alloc.reserve(1024);
    thrower::reset(3);
    {
        sub_array<thrower> a;
        EXPECT_ANY_THROW(a.reserve_and_init(alloc, 4));
        EXPECT_EQ(a.size(), 2u);
        EXPECT_EQ(thrower::live, 2);
    }
    EXPECT_EQ(thrower::live, 0);
}//()



//=======================
//----ITERATION
//=======================
static_assert(std::is_same<sub_array<int>::iterator, int*>::value,             "iterator is a pointer");
static_assert(std::is_same<sub_array<int>::const_iterator, const int*>::value, "const_iterator is a pointer");

TEST(sub_array, never_reserved_array_is_empty_range)
{
    sub_array<int> a;
    const sub_array<int> &c = a;
    EXPECT_TRUE(a.empty());
    EXPECT_EQ(a.data(), nullptr);
    EXPECT_EQ(a.begin(), a.end());
    EXPECT_EQ(c.begin(), c.end());
    for (int x : a) { (void)x; ADD_FAILURE(); }
}//()

TEST(sub_array, iterators_work_with_std_algorithms)
{
    blocks_allocator alloc;
    alloc.reserve(1024);

    sub_array<int> a;
    a.reserve(alloc, 5);
    for (int i : {4, 1, 3, 5, 2})
        a.push(i);
    EXPECT_FALSE(a.empty());

    std::sort(a.begin(), a.end());
    int expected = 1;
    for (int x : a)
        EXPECT_EQ(x, expected++);

    const sub_array<int> &c = a;
    EXPECT_EQ(std::accumulate(c.begin(), c.end(), 0), 15);
    EXPECT_EQ(c.data(), &c[0]);
    EXPECT_EQ(a.end() - a.begin(), 5);
}//()



//=======================
//----ALIGNMENT
//=======================
namespace {
    struct alignas(32) simd4d { double v[4]; };
}//{}

TEST(sub_array, over_aligned_type_is_aligned)
{
    blocks_allocator alloc;
    alloc.reserve(1024);
    (void)alloc.allocate_block(8);             //next default-aligned offset is 16: not 32

    sub_array<simd4d> a;
    a.reserve(alloc, 2);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(a.get_block().data()) % alignof(simd4d), 0u);

    sub_array<simd4d> b;
    (void)alloc.allocate_block(8);
    b.reserve_and_init(alloc, 2);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(b.data()) % alignof(simd4d), 0u);
}//()

TEST(sub_array_death, set_block_misaligned_asserts)
{
    blocks_allocator alloc;
    alloc.reserve(1024);
    (void)alloc.allocate_block(8);
    auto block = alloc.allocate_block(64, 16);  //offset 16: aligned to 16, not to 32

    sub_array<simd4d> a;
    EXPECT_DEATH(a.set_block(block), "MEMORY ERROR");
    EXPECT_DEATH(sub_array<simd4d>{block}, "MEMORY ERROR");
}//()



//=======================
//----PUSH MOVE / EMPLACE
//=======================
TEST(sub_array, push_rvalue_moves)
{
    blocks_allocator alloc;
    alloc.reserve(1024);

    sub_array<heap_text> a;
    a.reserve(alloc, 2);
    heap_text s(64, 'x');
    const char *buffer = s.data;
    a.push(std::move(s));

    EXPECT_EQ(a[0].size, 64u);
    EXPECT_EQ(a[0].data, buffer);      //same buffer: moved, not copied
}//()

TEST(sub_array, emplace_builds_in_place_and_returns_element)
{
    blocks_allocator alloc;
    alloc.reserve(1024);

    sub_array<heap_text> a;
    a.reserve(alloc, 2);
    heap_text &e = a.emplace(size_t(3), 'z');

    EXPECT_TRUE(e.equals("zzz"));
    EXPECT_EQ(&e, &a[0]);
    EXPECT_EQ(a.size(), 1u);
}//()

//a struct with no constructor is built with braces, like in darray
TEST(sub_array, emplace_builds_an_aggregate)
{
    struct vertex { float x, y, z; };

    blocks_allocator alloc;
    alloc.reserve(1024);

    sub_array<vertex> a;
    a.reserve(alloc, 2);
    vertex &v = a.emplace(1.0f, 2.0f, 3.0f);

    EXPECT_EQ(v.y, 2.0f);
    EXPECT_EQ(&v, &a[0]);
    EXPECT_EQ(a.size(), 1u);
}//()

TEST(sub_array_death, emplace_past_capacity_asserts)
{
    blocks_allocator alloc;
    alloc.reserve(1024);

    sub_array<heap_text> a;
    a.reserve(alloc, 1);
    a.emplace("a");
    EXPECT_DEATH(a.emplace("b"), "MEMORY ERROR");
}//()

TEST(sub_array, emplace_throwing_ctor_leaves_size_unchanged)
{
    blocks_allocator alloc;
    alloc.reserve(1024);
    thrower::reset(2);
    {
        sub_array<thrower> a;
        a.reserve(alloc, 4);
        a.emplace();                    //built 1
        EXPECT_ANY_THROW(a.emplace());  //built 2 throws
        EXPECT_EQ(a.size(), 1u);
        EXPECT_EQ(thrower::live, 1);
    }
    EXPECT_EQ(thrower::live, 0);
}//()



//=======================
//----MOVE
//=======================
static_assert(std::is_nothrow_move_constructible<sub_array<heap_text>>::value, "sub_array move must be noexcept");
static_assert(std::is_nothrow_move_assignable<sub_array<heap_text>>::value,    "sub_array move assign must be noexcept");

TEST(sub_array, move_ctor_takes_block_and_empties_source)
{
    blocks_allocator alloc;
    alloc.reserve(1024);
    tracked::live = 0;
    {
        sub_array<tracked> a;
        a.reserve(alloc, 4);
        a.emplace(1);
        a.emplace(2);
        const tracked *data = a.data();

        sub_array<tracked> b{std::move(a)};
        EXPECT_EQ(b.size(), 2u);
        EXPECT_EQ(b.capacity(), 4u);
        EXPECT_EQ(b.data(), data);     //same block: nothing copied
        EXPECT_EQ(b[1].value, 2);
        EXPECT_TRUE(a.empty());
        EXPECT_EQ(a.capacity(), 0u);
        EXPECT_EQ(a.begin(), a.end());
        EXPECT_EQ(tracked::live, 2);
    }
    EXPECT_EQ(tracked::live, 0);       //destroyed once, by b
}//()

TEST(sub_array, move_assign_destroys_old_and_takes_block)
{
    blocks_allocator alloc;
    alloc.reserve(1024);
    tracked::live = 0;
    {
        sub_array<tracked> a;
        a.reserve(alloc, 2);
        a.emplace(1);

        sub_array<tracked> b;
        b.reserve(alloc, 3);
        b.emplace(7);
        b.emplace(8);
        b.emplace(9);
        EXPECT_EQ(tracked::live, 4);

        b = std::move(a);
        EXPECT_EQ(tracked::live, 1);   //b's 3 old elements destroyed
        EXPECT_EQ(b.size(), 1u);
        EXPECT_EQ(b[0].value, 1);
        EXPECT_TRUE(a.empty());

        sub_array<tracked> &self = b;
        b = std::move(self);           //self move: unchanged
        EXPECT_EQ(b.size(), 1u);
        EXPECT_EQ(tracked::live, 1);
    }
    EXPECT_EQ(tracked::live, 0);
}//()



//=======================
//----ALLOCATOR EXPAND
//=======================
TEST(sub_array, elements_survive_allocator_expand)
{
    blocks_allocator alloc;
    alloc.reserve(1024);

    sub_array<heap_text> a;
    a.reserve(alloc, 2);
    a.emplace("hello");
    a.emplace(size_t(40), 'y');

    alloc.expand(4096);                //buffer moved with memcpy

    EXPECT_TRUE(a[0].equals("hello"));
    EXPECT_EQ(a[1].size, 40u);
    EXPECT_EQ(a[1].data[39], 'y');
}//()
