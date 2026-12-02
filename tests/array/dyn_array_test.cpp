//
// edera - tests for edera/array/dyn_array.h
//

#include <gtest/gtest.h>

#include <algorithm>
#include <numeric>
#include <string>
#include <vector>

#include "edera/array/dyn_array.h"

using edera::darray;



//=======================
//----COPY
//=======================
TEST(darray, copy_constructor_trivial)
{
    darray<int> a;
    a.reserve(4);
    a.push(1);
    a.push(2);

    darray<int> b(a);
    EXPECT_EQ(b.size(), 2u);
    EXPECT_EQ(b.capacity(), 4u);
    EXPECT_EQ(b[0], 1);
    EXPECT_EQ(b[1], 2);

    b[0] = 10;                       //independent copy
    EXPECT_EQ(a[0], 1);
}

TEST(darray, copy_constructor_non_trivial)
{
    darray<std::string> a;
    a.reserve(2);
    a.push(std::string(100, 'a'));   //heap allocated: a byte copy would double free

    darray<std::string> b(a);
    EXPECT_EQ(b.size(), 1u);
    EXPECT_EQ(b.capacity(), 2u);
    EXPECT_EQ(b[0], std::string(100, 'a'));

    b[0][0] = 'z';                   //independent copy
    EXPECT_EQ(a[0][0], 'a');
}

TEST(darray, copy_assign_non_trivial)
{
    darray<std::string> a;
    a.reserve(2);
    a.push(std::string(100, 'a'));

    darray<std::string> b;
    b.reserve(3);
    b.push(std::string(100, 'b'));   //destroyed by the assignment
    b.push(std::string(100, 'c'));

    b = a;
    EXPECT_EQ(b.size(), 1u);
    EXPECT_EQ(b[0], std::string(100, 'a'));
}

TEST(darray, copy_of_empty)
{
    darray<std::string> empty_src;
    darray<std::string> b(empty_src);
    EXPECT_EQ(b.capacity(), 0u);
    EXPECT_TRUE(b.empty());
}

TEST(darray, self_copy_assign_keeps_data)
{
    darray<std::string> a;
    a.reserve(2);
    a.push(std::string(100, 'a'));
    darray<std::string> &_same = a;

    a = _same;
    EXPECT_EQ(a.size(), 1u);
    EXPECT_EQ(a[0], std::string(100, 'a'));
}



//=======================
//----MOVE
//=======================
TEST(darray, move_constructor)
{
    darray<std::string> a;
    a.reserve(2);
    a.push(std::string(100, 'a'));

    darray<std::string> b(std::move(a));
    EXPECT_EQ(b.size(), 1u);
    EXPECT_EQ(b[0], std::string(100, 'a'));
    EXPECT_EQ(a.capacity(), 0u);     //source left empty
}

TEST(darray, move_assign_destroys_old_elements)
{
    darray<std::string> a;
    a.reserve(2);
    a.push(std::string(100, 'a'));

    darray<std::string> b;
    b.reserve(2);
    b.push(std::string(100, 'b'));   //must be destroyed: LeakSanitizer reports it otherwise

    b = std::move(a);
    EXPECT_EQ(b.size(), 1u);
    EXPECT_EQ(b[0], std::string(100, 'a'));
    EXPECT_EQ(a.capacity(), 0u);
}

TEST(darray, move_assign_of_empty)
{
    darray<std::string> empty_src;
    darray<std::string> b;
    b.reserve(2);
    b.push(std::string(100, 'b'));

    b = std::move(empty_src);
    EXPECT_EQ(b.capacity(), 0u);
    EXPECT_TRUE(b.empty());
}

TEST(darray, self_move_assign_keeps_data)
{
    darray<std::string> a;
    a.reserve(2);
    a.push(std::string(100, 'a'));
    darray<std::string> &_same = a;

    a = std::move(_same);
    EXPECT_EQ(a.size(), 1u);
    EXPECT_EQ(a[0], std::string(100, 'a'));
}



//=======================
//----ACCESS
//=======================
TEST(darray, access_and_at)
{
    darray<int> a;
    a.reserve(4);
    a.push(7);
    a.push(8);
    EXPECT_EQ(a[1], 8);

    const darray<int> &_c = a;
    EXPECT_EQ(_c[0], 7);

    EXPECT_EQ(*a.at(1), 8);
    EXPECT_TRUE(a.at(2) == a.end());   //size() is the end position
}

TEST(darray_death, access_beyond_size)
{
    darray<int> a;
    a.reserve(4);
    a.push(1);
    EXPECT_DEATH(a[1], "MEMORY ERROR");   //capacity 4, but only 1 element

    const darray<int> &_c = a;
    EXPECT_DEATH(_c[3], "MEMORY ERROR");
}

TEST(darray_death, at_beyond_end)
{
    darray<int> a;
    a.reserve(4);
    a.push(1);
    EXPECT_DEATH(a.at(2), "MEMORY ERROR");
}



//=======================
//----APPEND
//=======================
TEST(darray, append_with_room)
{
    darray<int> a;
    a.reserve(4);
    a.push(1);
    darray<int> b;
    b.reserve(2);
    b.push(2);
    b.push(3);

    a.append(b);
    EXPECT_EQ(a.size(), 3u);
    EXPECT_EQ(a.capacity(), 4u);   //no expansion needed
    EXPECT_EQ(a[2], 3);
}

TEST(darray, append_expands_exactly)
{
    darray<int> a;
    a.reserve(2);
    a.push(1);
    darray<int> b;
    b.reserve(3);
    b.push(2);
    b.push(3);
    b.push(4);

    a.append(b);
    EXPECT_EQ(a.size(), 4u);
    EXPECT_EQ(a.capacity(), 4u);   //1 free slot + 2 added
    EXPECT_EQ(a[3], 4);
}

TEST(darray, append_non_trivial)
{
    darray<std::string> a;
    a.reserve(1);
    a.push(std::string(100, 'a'));
    darray<std::string> b;
    b.reserve(1);
    b.push(std::string(100, 'b'));

    a.append(b);
    EXPECT_EQ(a.size(), 2u);
    EXPECT_EQ(a[1], std::string(100, 'b'));
    EXPECT_EQ(b[0], std::string(100, 'b'));   //source untouched
}

TEST(darray, append_self)
{
    darray<std::string> a;
    a.reserve(2);
    a.push(std::string(100, 'a'));
    a.push(std::string(100, 'b'));

    a.append(a);
    EXPECT_EQ(a.size(), 4u);
    EXPECT_EQ(a[2], std::string(100, 'a'));
    EXPECT_EQ(a[3], std::string(100, 'b'));
}



//=======================
//----INFO
//=======================
TEST(darray, allocation_size_in_bytes)
{
    darray<double> a;
    a.reserve(5);
    EXPECT_EQ(a.capacity(), 5u);
    EXPECT_EQ(a.allocation_size(), 5u * sizeof(double));
}



//=======================
//----EXCEPTION SAFETY
//=======================
namespace {
    //own exception type: std::runtime_error trips a known Ubuntu libc++ + ASan false positive (alloc-dealloc-mismatch)
    struct construction_failed {};

    //counts the live objects and throws on the n-th construction
    struct thrower
    {
        static int live;
        static int throw_at;   //0: never throw
        static int built;

        thrower(){ _check(); ++live; }
        thrower(const thrower &){ _check(); ++live; }
        ~thrower(){ --live; }

        static void reset(int at){ live = 0; built = 0; throw_at = at; }
        static void _check(){
            if(throw_at != 0 && ++built == throw_at)
                throw construction_failed{};
        }
    };
    int thrower::live     = 0;
    int thrower::throw_at = 0;
    int thrower::built    = 0;
}

TEST(darray_exceptions, push_that_throws_is_not_counted)
{
    thrower::reset(0);
    thrower item;
    {
        darray<thrower> a;
        a.reserve(2);
        thrower::reset(1);
        thrower::live = 1;                         //item
        EXPECT_THROW(a.push(item), construction_failed);
        EXPECT_EQ(a.size(), 0u);                   //the failed slot was given back
        thrower::reset(0);
        thrower::live = 1;
        a.push(item);
        EXPECT_EQ(a.size(), 1u);
        EXPECT_EQ(thrower::live, 2);
    }
    EXPECT_EQ(thrower::live, 1);                   //only item left: nothing destroyed twice
}

TEST(darray_exceptions, sized_constructor_that_throws_destroys_built_elements)
{
    thrower::reset(3);                             //the 3rd element throws
    EXPECT_THROW(darray<thrower> a(5), construction_failed);
    EXPECT_EQ(thrower::live, 0);                   //the 2 elements already built were destroyed
}

TEST(darray_exceptions, copy_that_throws_destroys_built_elements)
{
    thrower::reset(0);
    {
        darray<thrower> a(4);
        thrower::reset(3);
        thrower::live = 4;
        EXPECT_THROW(darray<thrower> b(a), construction_failed);
        EXPECT_EQ(thrower::live, 4);               //only the source elements are alive
    }
    EXPECT_EQ(thrower::live, 0);
}



//=======================
//----CLEAR
//=======================
namespace {
    struct dtor_counter
    {
        static int destroyed;
        ~dtor_counter(){ ++destroyed; }
    };
    int dtor_counter::destroyed = 0;
}

TEST(darray, clear_destroys_every_element_once)
{
    darray<dtor_counter> a;
    a.reserve(4);
    a.insert();
    a.insert();
    a.insert();
    dtor_counter::destroyed = 0;
    a.clear();
    EXPECT_EQ(dtor_counter::destroyed, 3);
    EXPECT_TRUE(a.empty());
    EXPECT_EQ(a.capacity(), 4u);   //memory kept
}

TEST(darray, clear_on_empty)
{
    darray<std::string> never_reserved;
    never_reserved.clear();
    EXPECT_TRUE(never_reserved.empty());

    darray<std::string> a;
    a.reserve(2);
    a.clear();
    EXPECT_TRUE(a.empty());
}



//=======================
//----RESERVE
//=======================
TEST(darray, reserve_destroys_existing_elements)
{
    darray<std::string> a;
    a.reserve(2);
    a.push(std::string(100, 'a'));   //heap allocated: LeakSanitizer reports it if not destroyed

    a.reserve(4);
    EXPECT_TRUE(a.empty());
    EXPECT_EQ(a.capacity(), 4u);

    a.push(std::string(100, 'b'));
    EXPECT_EQ(a[0], std::string(100, 'b'));
}

TEST(darray, reserve_counts_destructors)
{
    darray<dtor_counter> a;
    a.reserve(3);
    a.insert();
    a.insert();
    dtor_counter::destroyed = 0;
    a.reserve(5);
    EXPECT_EQ(dtor_counter::destroyed, 2);
}



//=======================
//----EXPAND
//=======================
namespace {
    //points to itself: a bytes copy would leave it pointing to the old buffer
    struct self_ref
    {
        self_ref *_self;
        self_ref()                : _self(this) {}
        self_ref(const self_ref &): _self(this) {}
        self_ref(self_ref &&)     : _self(this) {}
        bool valid()const{ return _self == this; }
    };
}

TEST(darray, expand_trivial_keeps_values)
{
    darray<int> a;
    a.reserve(2);
    a.push(1);
    a.push(2);
    a.expand(3);
    EXPECT_EQ(a.capacity(), 5u);
    EXPECT_EQ(a.size(), 2u);
    EXPECT_EQ(a[1], 2);
}

TEST(darray, expand_moves_elements_by_constructor)
{
    darray<self_ref> a;
    a.reserve(1);
    a.insert();
    a.expand(4);
    EXPECT_EQ(a.capacity(), 5u);
    EXPECT_TRUE(a[0].valid());       //rebuilt in the new buffer
}

TEST(darray, expand_non_trivial_keeps_values)
{
    darray<std::string> a;
    a.reserve(2);
    a.push(std::string(100, 'a'));
    a.push(std::string(100, 'b'));
    a.expand(2);
    EXPECT_EQ(a.size(), 2u);
    EXPECT_EQ(a[0], std::string(100, 'a'));
    EXPECT_EQ(a[1], std::string(100, 'b'));
    a.push(std::string(100, 'c'));
    EXPECT_EQ(a[2], std::string(100, 'c'));
}

TEST(darray, expand_on_empty_reserves)
{
    darray<std::string> a;
    a.expand(3);
    EXPECT_EQ(a.capacity(), 3u);
    EXPECT_TRUE(a.empty());
}

TEST(darray_exceptions, expand_that_throws_leaves_array_untouched)
{
    thrower::reset(0);
    {
        darray<thrower> a(3);        //thrower has no move constructor: expand copies
        thrower::reset(2);           //the 2nd copy throws
        thrower::live = 3;
        EXPECT_THROW(a.expand(2), construction_failed);
        EXPECT_EQ(a.size(), 3u);     //original elements kept
        EXPECT_EQ(a.capacity(), 3u);
        EXPECT_EQ(thrower::live, 3); //the copy already built was destroyed
        thrower::reset(0);
        thrower::live = 3;
    }
    EXPECT_EQ(thrower::live, 0);
}



//=======================
//----SIZE OVERFLOW
//=======================
TEST(darray_death, reserve_rejects_size_overflow)
{
    darray<int> a;
    EXPECT_DEATH(a.reserve(SIZE_MAX / 4 + 1), "MEMORY ERROR");   //4 * n would wrap to 4
}

TEST(darray_death, expand_rejects_size_overflow)
{
    darray<int> a;
    a.reserve(2);
    EXPECT_DEATH(a.expand(SIZE_MAX / 4 + 1), "MEMORY ERROR");

    darray<std::string> b;
    b.reserve(2);
    EXPECT_DEATH(b.expand(SIZE_MAX / sizeof(std::string) + 1), "MEMORY ERROR");
}

TEST(darray_death, sized_constructor_rejects_size_overflow)
{
    EXPECT_DEATH(darray<int> a(SIZE_MAX / 4 + 1), "MEMORY ERROR");
}



//=======================
//----ALIGNMENT
//=======================
TEST(darray, custom_alignment)
{
    darray<int, 64> a;               //array start on a cache line
    a.reserve(4);
    a.push(1);
    a.push(2);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(a.data()) % 64, 0u);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(&a[1]) % alignof(int), 0u);

    darray<double> b;                //default: alignof(double)
    b.reserve(2);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(b.data()) % alignof(double), 0u);
}



//=======================
//----PUSH EXPAND
//=======================
TEST(darray, push_expand_grows_only_when_full)
{
    darray<int> a;
    a.push_expand(1);
    EXPECT_EQ(a.capacity(), 1u);     //empty -> 1
    a.push_expand(2);
    EXPECT_EQ(a.capacity(), 2u);     //x2
    a.push_expand(3);
    EXPECT_EQ(a.capacity(), 4u);
    a.push_expand(4);
    EXPECT_EQ(a.capacity(), 4u);     //room left: no growth
    EXPECT_EQ(a.size(), 4u);
    EXPECT_EQ(a[3], 4);
}

TEST(darray, push_expand_non_trivial)
{
    darray<std::string> a;
    for (int i = 0; i < 10; ++i)
        a.push_expand(std::string(50, char('a' + i)));
    EXPECT_EQ(a.size(), 10u);
    EXPECT_EQ(a.capacity(), 16u);
    EXPECT_EQ(a[9], std::string(50, 'j'));
}

TEST(darray, push_expand_own_element)
{
    darray<std::string> a;
    a.reserve(1);
    a.push(std::string(100, 'a'));
    a.push_expand(a[0]);             //a[0] lives in the buffer that expand() moves
    EXPECT_EQ(a.size(), 2u);
    EXPECT_EQ(a[1], std::string(100, 'a'));

    a.push_expand(std::move(a[1]));  //full again: rvalue of an own element
    EXPECT_EQ(a.size(), 3u);
    EXPECT_EQ(a[2], std::string(100, 'a'));
}

TEST(darray_death, push_never_grows)
{
    darray<int> a;
    a.reserve(1);
    a.push(1);
    EXPECT_DEATH(a.push(2), "MEMORY ERROR");   //push() never allocates
}



//=======================
//----STD ALGORITHMS
//=======================
TEST(darray, works_with_std_algorithms)
{
    darray<int> a;
    a.reserve(5);
    for (int v : {5, 3, 1, 4, 2})
        a.push(v);

    std::sort(a.begin(), a.end());
    EXPECT_EQ(a[0], 1);
    EXPECT_EQ(a[4], 5);

    EXPECT_EQ(std::find(a.begin(), a.end(), 4) - a.begin(), 3);
    EXPECT_EQ(std::accumulate(a.begin(), a.end(), 0), 15);

    int sum = 0;
    for (int v : a)                  //range-for
        sum += v;
    EXPECT_EQ(sum, 15);

    const darray<int> &_c = a;
    EXPECT_EQ(std::count_if(_c.begin(), _c.end(), [](int v){ return v > 2; }), 3);
}

TEST(darray, iterators_on_empty)
{
    darray<int> never_reserved;
    EXPECT_EQ(never_reserved.begin(), never_reserved.end());
    for (int v : never_reserved)
        (void)v;
}



//=======================
//----EMPLACE & DATA
//=======================
namespace {
    struct vertex { float x, y, z; };   //aggregate: built with braces
}

TEST(darray, emplace_builds_in_place)
{
    darray<std::string> a;
    a.reserve(2);
    std::string &_s = a.emplace(5, 'x');   //std::string(5, 'x')
    EXPECT_EQ(_s, "xxxxx");
    EXPECT_EQ(&_s, &a[0]);

    darray<vertex> v;
    v.reserve(1);
    vertex &_p = v.emplace(1.0f, 2.0f, 3.0f);
    EXPECT_EQ(_p.y, 2.0f);
}

TEST(darray, emplace_uses_constructor_not_initializer_list)
{
    darray<std::vector<int>> a;
    a.reserve(1);
    a.emplace(3, 1);                       //std::vector<int>(3, 1): three ones, like std emplace
    EXPECT_EQ(a[0].size(), 3u);
}

TEST(darray, emplace_expand_grows_only_when_full)
{
    darray<std::string> a;
    a.emplace_expand(3, 'a');
    EXPECT_EQ(a.capacity(), 1u);
    a.emplace_expand(3, 'b');
    EXPECT_EQ(a.capacity(), 2u);
    a.emplace_expand(a[0]);                //argument is an element of the full array
    EXPECT_EQ(a.capacity(), 4u);
    EXPECT_EQ(a[2], "aaa");
}

TEST(darray_death, emplace_on_full_array)
{
    darray<int> a;
    a.reserve(1);
    a.emplace(1);
    EXPECT_DEATH(a.emplace(2), "MEMORY ERROR");
}

TEST(darray, writable_data)
{
    darray<int> a;
    EXPECT_EQ(a.data(), nullptr);          //nothing reserved
    a.reserve(3);
    a.push(0);
    a.push(0);
    int *_raw = a.data();                  //e.g. handed to a GPU upload or a BLAS call
    _raw[1] = 42;
    EXPECT_EQ(a[1], 42);
}

