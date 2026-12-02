//
// edera - tests for edera/array/fix_array.h
//

#include <gtest/gtest.h>

#include <algorithm>
#include <numeric>
#include <string>

#include "edera/array/fix_array.h"

using edera::xarray;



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



//=======================
//----LIFETIME
//=======================
TEST(xarray, builds_no_element_up_front)
{
    tracked::reset();
    {
        xarray<tracked, 8> a;               //tracked has no default constructor
        EXPECT_EQ(a.size(), 0u);
        EXPECT_EQ(a.capacity(), 8u);
    }
    EXPECT_EQ(tracked::constructed, 0);
    EXPECT_EQ(tracked::destroyed, 0);
}

TEST(xarray, destroys_each_element_once)
{
    tracked::reset();
    {
        xarray<tracked, 8> a;
        a.emplace(1);
        a.emplace(2);
        a.emplace(3);
    }
    EXPECT_EQ(tracked::constructed, 3);
    EXPECT_EQ(tracked::destroyed, 3);
}

TEST(xarray, pop_and_clear_destroy_once)
{
    tracked::reset();
    {
        xarray<tracked, 4> a;
        a.emplace(1);
        a.emplace(2);
        a.emplace(3);
        a.pop();                            //destroys 3
        EXPECT_EQ(tracked::destroyed, 1);
        a.clear();                          //destroys 1, 2
        EXPECT_EQ(tracked::destroyed, 3);
    }                                       //nothing left to destroy
    EXPECT_EQ(tracked::constructed, 3);
    EXPECT_EQ(tracked::destroyed, 3);
}

TEST(xarray, pop_on_empty_does_nothing)
{
    tracked::reset();
    {
        xarray<tracked, 2> a;
        a.pop();                            //no underflow: size stays 0, nothing destroyed
        EXPECT_EQ(a.size(), 0u);
        EXPECT_EQ(tracked::destroyed, 0);

        a.emplace(1);
        a.pop();
        a.pop();                            //emptied by pop, then popped again
        EXPECT_EQ(a.size(), 0u);
        a.emplace(2);                       //still usable
        ASSERT_EQ(a.size(), 1u);
        EXPECT_EQ(a[0].value, 2);
    }
    EXPECT_EQ(tracked::constructed, tracked::destroyed);
}

TEST(xarray, push_after_pop_builds_a_new_element)
{
    xarray<std::string, 2> a;
    a.push(std::string(100, 'a'));          //heap allocated: a double destruction is a double free
    a.pop();
    a.push(std::string(100, 'b'));          //built in the freed slot, not assigned over a dead object
    ASSERT_EQ(a.size(), 1u);
    EXPECT_EQ(a[0], std::string(100, 'b'));
}

TEST(xarray, emplace_aggregate)
{
    struct vertex { float x, y, z; };
    xarray<vertex, 2> a;
    vertex &v = a.emplace(1.f, 2.f, 3.f);
    EXPECT_EQ(v.y, 2.f);
    EXPECT_EQ(a.size(), 1u);
}

TEST(xarray, storage_is_aligned)
{
    struct alignas(32) wide { char c; };
    xarray<wide, 3> a;
    a.emplace();
    a.emplace();
    EXPECT_EQ(reinterpret_cast<uintptr_t>(&a[1]) % 32, 0u);
}



//=======================
//----ACCESS & INFO
//=======================
TEST(xarray, empty_and_full)
{
    xarray<int, 2> a;
    EXPECT_TRUE(a.empty());
    EXPECT_FALSE(a.full());
    a.push(1);
    EXPECT_FALSE(a.empty());
    EXPECT_FALSE(a.full());
    a.push(2);
    EXPECT_TRUE(a.full());
    a.pop();
    EXPECT_FALSE(a.full());
}

TEST(xarray, range_for_visits_live_elements)
{
    xarray<int, 8> a;
    for(int i = 1; i <= 4; ++i)
        a.push(i);

    int sum   = 0;
    int count = 0;
    for(int v : a){
        sum += v;
        ++count;
    }
    EXPECT_EQ(count, 4);                    //only live elements, not the capacity
    EXPECT_EQ(sum, 10);

    const xarray<int, 8> &_c = a;
    EXPECT_EQ(std::accumulate(_c.begin(), _c.end(), 0), 10);
}

TEST(xarray, std_sort_through_iterators)
{
    xarray<int, 8> a;
    for(int v : {5, 3, 8, 1})
        a.push(v);
    std::sort(a.begin(), a.end());
    EXPECT_TRUE(std::is_sorted(a.begin(), a.end()));
    EXPECT_EQ(a[0], 1);
    EXPECT_EQ(a[3], 8);
}

TEST(xarray, data_points_to_first_element)
{
    xarray<int, 4> a;
    a.push(1);
    a.push(2);
    int *_p = a.data();                     //non const: writable
    _p[1] = 20;
    EXPECT_EQ(a[1], 20);
    EXPECT_EQ(a.data(), a.begin());
    EXPECT_EQ(a.end() - a.begin(), 2);
}



//=======================
//----COPY & MOVE
//=======================
TEST(xarray, copy_constructor_non_trivial)
{
    xarray<std::string, 4> a;
    a.push(std::string(100, 'a'));
    a.push(std::string(100, 'b'));

    xarray<std::string, 4> b(a);
    ASSERT_EQ(b.size(), 2u);
    EXPECT_EQ(b[1], std::string(100, 'b'));

    b[0][0] = 'z';                          //independent copy
    EXPECT_EQ(a[0][0], 'a');
}

TEST(xarray, copy_assign_destroys_old_elements)
{
    tracked::reset();
    {
        xarray<tracked, 4> a;
        a.emplace(1);

        xarray<tracked, 4> b;
        b.emplace(7);
        b.emplace(8);

        b = a;
        ASSERT_EQ(b.size(), 1u);
        EXPECT_EQ(b[0].value, 1);
        EXPECT_EQ(tracked::destroyed, 2);   //7 and 8
    }
    EXPECT_EQ(tracked::constructed, tracked::destroyed);
}

TEST(xarray, self_copy_assign_keeps_data)
{
    xarray<std::string, 2> a;
    a.push(std::string(100, 'a'));
    xarray<std::string, 2> &ref = a;
    a = ref;
    ASSERT_EQ(a.size(), 1u);
    EXPECT_EQ(a[0], std::string(100, 'a'));
}

TEST(xarray, move_leaves_source_empty)
{
    tracked::reset();
    {
        xarray<tracked, 4> a;
        a.emplace(1);
        a.emplace(2);

        xarray<tracked, 4> b(std::move(a));
        EXPECT_EQ(a.size(), 0u);
        ASSERT_EQ(b.size(), 2u);
        EXPECT_EQ(b[1].value, 2);

        xarray<tracked, 4> c;
        c.emplace(9);
        c = std::move(b);
        EXPECT_EQ(b.size(), 0u);
        ASSERT_EQ(c.size(), 2u);
        EXPECT_EQ(c[0].value, 1);
    }
    EXPECT_EQ(tracked::constructed, tracked::destroyed);
}



//=======================
//----EXCEPTIONS
//=======================
namespace {

    struct construction_failed {};

    //throws on the n-th copy
    struct thrower
    {
        static int live;
        static int throw_at;

        thrower(){ ++live; }
        thrower(const thrower&){
            if(--throw_at == 0)
                throw construction_failed{};
            ++live;
        }
        ~thrower(){ --live; }
    };
    int thrower::live     = 0;
    int thrower::throw_at = 0;

}//{}

TEST(xarray_exceptions, failed_push_is_not_counted)
{
    thrower::live = 0;
    {
        xarray<thrower, 4> a;
        a.emplace();
        thrower item;
        thrower::throw_at = 1;
        EXPECT_THROW(a.push(item), construction_failed);
        EXPECT_EQ(a.size(), 1u);
    }
    EXPECT_EQ(thrower::live, 0);
}

TEST(xarray_exceptions, failed_copy_destroys_built_elements)
{
    thrower::live = 0;
    {
        xarray<thrower, 4> a;
        a.emplace();
        a.emplace();
        a.emplace();
        thrower::throw_at = 3;              //the third copy throws
        using array_t = xarray<thrower, 4>;
        EXPECT_THROW(array_t b(a), construction_failed);
        EXPECT_EQ(thrower::live, 3);        //only the source elements are alive
    }
    EXPECT_EQ(thrower::live, 0);
}



//=======================
//----DEATH
//=======================
TEST(xarray_death, push_on_full_aborts)
{
    xarray<int, 1> a;
    a.push(1);
    EXPECT_DEATH(a.push(2), "MEMORY ERROR");
}

TEST(xarray_death, index_out_of_live_elements_aborts)
{
    xarray<int, 4> a;
    a.push(1);
    EXPECT_DEATH(a[1], "MEMORY ERROR");     //capacity 4, but only 1 element

    const xarray<int, 4> &_c = a;
    EXPECT_DEATH(_c[1], "MEMORY ERROR");
}
