//
// edera - tests for edera/array/kns_array.h
//

#include <gtest/gtest.h>

#include <algorithm>
#include <numeric>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>

#include "edera/array/kns_array.h"

using edera::karray;



namespace {

    //no default constructor: karray must build each element directly
    struct no_default
    {
        int value;
        explicit no_default(int v) : value{v} {}
    };

    static_assert(std::is_trivially_copyable_v<karray<int, 4>>);

    constexpr int k_src[3] = {4, 5, 6};
    constexpr karray<int, 3> k_const(k_src);
    static_assert(k_const[0] == 4 && k_const[2] == 6);

    TEST(karray, construct_and_copy_without_default_constructor)
    {
        const no_default src[2] = {no_default{1}, no_default{2}};

        karray<no_default, 2> a(src);
        karray<no_default, 2> b(a);

        EXPECT_EQ(a[0].value, 1);
        EXPECT_EQ(a[1].value, 2);
        EXPECT_EQ(b[0].value, 1);
        EXPECT_EQ(b[1].value, 2);
    }

    TEST(karray, assign_from_c_array_returns_self)
    {
        const int src[3] = {1, 2, 3};
        karray<int, 3> a;

        karray<int, 3> &r = (a = src);

        EXPECT_EQ(&r, &a);
        EXPECT_EQ(a[0], 1);
        EXPECT_EQ(a[1], 2);
        EXPECT_EQ(a[2], 3);
    }

    TEST(karray_death, index_out_of_range_aborts)
    {
        const int src[2] = {1, 2};
        karray<int, 2> a(src);
        const karray<int, 2> &c = a;

        EXPECT_DEATH(a[2], "MEMORY ERROR");
        EXPECT_DEATH(c[2], "MEMORY ERROR");
    }

    TEST(karray, chained_assign_from_c_array)
    {
        const int src[2] = {7, 8};
        karray<int, 2> a;
        karray<int, 2> b;

        b = (a = src);

        EXPECT_EQ(b[0], 7);
        EXPECT_EQ(b[1], 8);
    }



    //counts constructions and destructions: every built object must be destroyed exactly once
    struct tracked
    {
        static int constructed;
        static int destroyed;

        int value = 0;

        tracked() { ++constructed; }
        explicit tracked(int v) : value{v} { ++constructed; }
        tracked(const tracked &o) : value{o.value} { ++constructed; }
        tracked(tracked &&o)noexcept : value{o.value} { o.value = -1; ++constructed; }
        tracked& operator =(const tracked&) = default;
        tracked& operator =(tracked &&o)noexcept { value = o.value; o.value = -1; return *this; }
        ~tracked() { ++destroyed; }

        static void reset() { constructed = 0; destroyed = 0; }
    };

    int tracked::constructed = 0;
    int tracked::destroyed = 0;



    //===============
    //----LAYOUT
    //===============
    static_assert(sizeof(karray<int, 4>) == 4 * sizeof(int));
    static_assert(alignof(karray<double, 2>) == alignof(double));
    static_assert(karray<int, 5>{}.size() == 5);
    static_assert(std::is_nothrow_move_constructible_v<karray<tracked, 2>>);
    static_assert(!std::is_default_constructible_v<karray<no_default, 2>>);
    static_assert(!std::is_convertible_v<const int(&)[2], karray<int, 2>>);   //C-array ctor is explicit



    //===================
    //----CONSTRUCTION
    //===================
    TEST(karray, value_initialization_zeroes_elements)
    {
        karray<int, 4> a{};

        for(size_t i = 0; i < a.size(); ++i)
            EXPECT_EQ(a[i], 0);
    }

    TEST(karray, construct_from_c_array_copies_each_element)
    {
        const int src[4] = {10, 20, 30, 40};
        karray<int, 4> a(src);

        ASSERT_EQ(a.size(), 4u);
        for(size_t i = 0; i < 4; ++i)
            EXPECT_EQ(a[i], src[i]);
    }

    TEST(karray, construct_from_c_array_builds_each_element_once)
    {
        tracked::reset();
        {
            const tracked src[3] = {tracked{1}, tracked{2}, tracked{3}};
            tracked::reset();

            karray<tracked, 3> a(src);

            EXPECT_EQ(tracked::constructed, 3);   //copy-constructed only, no default + assign
            EXPECT_EQ(a[2].value, 3);
        }
        EXPECT_EQ(tracked::destroyed, 3 + 3);     //karray and src
    }

    TEST(karray, copy_is_independent)
    {
        const int src[3] = {1, 2, 3};
        karray<int, 3> a(src);
        karray<int, 3> b(a);

        b[0] = 99;

        EXPECT_EQ(a[0], 1);
        EXPECT_EQ(b[0], 99);
        EXPECT_EQ(b[1], 2);
    }

    TEST(karray, move_moves_each_element)
    {
        const std::string src[2] = {std::string(64, 'a'), std::string(64, 'b')};
        karray<std::string, 2> a(src);

        karray<std::string, 2> b(std::move(a));

        EXPECT_EQ(b[0], src[0]);
        EXPECT_EQ(b[1], src[1]);
    }



    //=================
    //----ASSIGNMENT
    //=================
    TEST(karray, copy_assignment_overwrites_all)
    {
        const int s1[3] = {1, 2, 3};
        const int s2[3] = {4, 5, 6};
        karray<int, 3> a(s1);
        karray<int, 3> b(s2);

        b = a;

        EXPECT_EQ(b[0], 1);
        EXPECT_EQ(b[2], 3);
        a[0] = 7;
        EXPECT_EQ(b[0], 1);
    }

    TEST(karray, move_assignment_moves_each_element)
    {
        const std::string s1[2] = {std::string(64, 'x'), std::string(64, 'y')};
        karray<std::string, 2> a(s1);
        karray<std::string, 2> b;

        b = std::move(a);

        EXPECT_EQ(b[0], s1[0]);
        EXPECT_EQ(b[1], s1[1]);
    }

    TEST(karray, self_assignment_keeps_values)
    {
        const int src[2] = {5, 6};
        karray<int, 2> a(src);
        karray<int, 2> &alias = a;

        a = alias;

        EXPECT_EQ(a[0], 5);
        EXPECT_EQ(a[1], 6);
    }

    TEST(karray, assign_from_c_array_overwrites_existing)
    {
        const int s1[2] = {1, 2};
        const int s2[2] = {3, 4};
        karray<int, 2> a(s1);

        a = s2;

        EXPECT_EQ(a[0], 3);
        EXPECT_EQ(a[1], 4);
    }

    TEST(karray, lifecycle_balanced)
    {
        tracked::reset();
        {
            karray<tracked, 4> a;
            karray<tracked, 4> b(a);
            karray<tracked, 4> c(std::move(b));
            a = c;
            c = std::move(a);
        }
        EXPECT_EQ(tracked::constructed, 4 * 3);
        EXPECT_EQ(tracked::destroyed, tracked::constructed);
    }



    //=================
    //----DATA ACCESS
    //=================
    TEST(karray, data_points_to_first_element)
    {
        const int src[3] = {1, 2, 3};
        karray<int, 3> a(src);
        const karray<int, 3> &c = a;

        EXPECT_EQ(c.data(), &c[0]);
        EXPECT_EQ(c.data() + 2, &c[2]);
        EXPECT_EQ(c.data()[1], 2);
    }

    TEST(karray, write_through_index)
    {
        karray<int, 3> a{};

        a[1] = 42;

        EXPECT_EQ(a[0], 0);
        EXPECT_EQ(a[1], 42);
        EXPECT_EQ(a[2], 0);
    }

    TEST(karray, last_index_is_valid)
    {
        const int src[3] = {1, 2, 3};
        karray<int, 3> a(src);

        EXPECT_EQ(a[a.size() - 1], 3);
    }



    //================
    //----ITERATORS
    //================
    constexpr int sum_of(const karray<int, 3> &_a)
    {
        int total = 0;
        for(int v : _a)
            total += v;
        return total;
    }
    static_assert(sum_of(k_const) == 4 + 5 + 6);

    //N must be deducible with the same type as std::array / xarray (size_t)
    template <typename T, size_t N>
    size_t deduced_size(const karray<T, N>&)
    {
        return N;
    }

    TEST(karray, size_is_deducible_as_size_t)
    {
        karray<int, 7> a{};

        EXPECT_EQ(deduced_size(a), 7u);
    }

    TEST(karray, write_through_data)
    {
        karray<int, 3> a{};

        a.data()[2] = 9;

        EXPECT_EQ(a[2], 9);
    }

    TEST(karray, iterators_span_all_elements)
    {
        const int src[4] = {1, 2, 3, 4};
        karray<int, 4> a(src);
        const karray<int, 4> &c = a;

        EXPECT_EQ(a.begin(), a.data());
        EXPECT_EQ(a.end() - a.begin(), 4);
        EXPECT_EQ(c.end(), c.data() + 4);
        EXPECT_EQ(std::accumulate(c.begin(), c.end(), 0), 10);
    }

    TEST(karray, range_for_modifies_elements)
    {
        const int src[3] = {1, 2, 3};
        karray<int, 3> a(src);

        for(int &v : a)
            v *= 10;

        EXPECT_EQ(a[0], 10);
        EXPECT_EQ(a[1], 20);
        EXPECT_EQ(a[2], 30);
    }

    TEST(karray, works_with_std_algorithms)
    {
        const int src[5] = {5, 3, 1, 4, 2};
        karray<int, 5> a(src);

        std::sort(a.begin(), a.end());

        EXPECT_TRUE(std::is_sorted(a.begin(), a.end()));
        EXPECT_EQ(a[0], 1);
        EXPECT_EQ(a[4], 5);
    }



    //=====================
    //----THREAD SAFETY
    //=====================
    //different elements from different threads, no lock: must be race-free (run under TSan)
    TEST(karray_threads, disjoint_elements_without_lock)
    {
        karray<int, 2> a{};
        constexpr int k_loops = 100000;

        std::thread t0([&a]{ for(int i = 0; i < k_loops; ++i) ++a[0]; });
        std::thread t1([&a]{ for(int i = 0; i < k_loops; ++i) ++a[1]; });
        t0.join();
        t1.join();

        EXPECT_EQ(a[0], k_loops);
        EXPECT_EQ(a[1], k_loops);
    }

}//{}
