//
// edera - tests for edera/memory/base_iterator.h
//

#include <gtest/gtest.h>

#include "edera/memory/base_iterator.h"

using edera::base_iterator;
using edera::base_const_iterator;



//=======================
//----ITERATOR
//=======================
TEST(base_iterator, default_is_empty)
{
    const base_iterator<int> it;
    EXPECT_TRUE(it.empty());
}

TEST(base_iterator, increment_and_decrement)
{
    int values[3] = {1, 2, 3};
    base_iterator<int> it(&values[1]);
    EXPECT_EQ(*it, 2);

    ++it;
    EXPECT_EQ(*it, 3);

    --it;
    --it;
    EXPECT_EQ(*it, 1);
}

TEST(base_iterator, write_through_dereference)
{
    int values[2] = {1, 2};
    base_iterator<int> it(values);
    *it = 10;
    EXPECT_EQ(values[0], 10);
}

TEST(base_iterator, compare)
{
    int values[2] = {1, 2};
    const base_iterator<int> a(&values[0]);
    const base_iterator<int> b(&values[0]);
    const base_iterator<int> c(&values[1]);
    EXPECT_TRUE (a == b);
    EXPECT_FALSE(a != b);
    EXPECT_TRUE (a != c);
}

TEST(base_iterator, copy_and_assign)
{
    int values[2] = {1, 2};
    base_iterator<int> a(&values[1]);
    base_iterator<int> b(a);
    EXPECT_EQ(*b, 2);

    base_iterator<int> c;
    c = a;
    EXPECT_EQ(*c, 2);

    c = &values[0];
    EXPECT_EQ(*c, 1);
}



//=======================
//----CONST ITERATOR
//=======================
TEST(base_const_iterator, increment_and_decrement)
{
    const int values[3] = {1, 2, 3};
    base_const_iterator<int> it(&values[1]);
    ++it;
    EXPECT_EQ(*it, 3);
    --it;
    --it;
    EXPECT_EQ(*it, 1);
}

TEST(base_const_iterator, const_usage)
{
    const int values[2] = {5, 6};
    const base_const_iterator<int> a(values);
    const base_const_iterator<int> b(values);
    EXPECT_EQ(*a, 5);
    EXPECT_FALSE(a.empty());
    EXPECT_TRUE(a == b);
}
