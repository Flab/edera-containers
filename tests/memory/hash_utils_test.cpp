//
// edera - tests for edera/memory/hash_utils.h
//

#include <gtest/gtest.h>

#include <string>
#include <type_traits>

#include "edera/memory/hash_utils.h"

using edera::hash_utils;



//=======================
//----PRIME NUMBERS
//=======================
TEST(hash_utils, is_prime_small_values)
{
    EXPECT_FALSE(hash_utils::is_prime(0));
    EXPECT_FALSE(hash_utils::is_prime(1));
    EXPECT_TRUE (hash_utils::is_prime(2));
    EXPECT_TRUE (hash_utils::is_prime(3));
    EXPECT_FALSE(hash_utils::is_prime(4));
    EXPECT_TRUE (hash_utils::is_prime(7));
    EXPECT_FALSE(hash_utils::is_prime(9));
    EXPECT_TRUE (hash_utils::is_prime(97));
    EXPECT_FALSE(hash_utils::is_prime(100));
}

TEST(hash_utils, is_prime_is_constexpr)
{
    static_assert( hash_utils::is_prime(13), "");
    static_assert(!hash_utils::is_prime(1),  "");
}

TEST(hash_utils, offset_to_prime_num)
{
    EXPECT_EQ(hash_utils::offset_to_prime_num(0),  2u);
    EXPECT_EQ(hash_utils::offset_to_prime_num(1),  2u);
    EXPECT_EQ(hash_utils::offset_to_prime_num(7),  7u);
    EXPECT_EQ(hash_utils::offset_to_prime_num(10), 11u);
    EXPECT_EQ(hash_utils::offset_to_prime_num(90), 97u);
}

//the largest uint32_t prime: i * i must not overflow
TEST(hash_utils, is_prime_near_uint32_max)
{
    EXPECT_TRUE (hash_utils::is_prime(4294967291u));   //largest uint32_t prime
    EXPECT_FALSE(hash_utils::is_prime(4294967295u));   //3 * 5 * 17 * 257 * 65537
    EXPECT_FALSE(hash_utils::is_prime(4294836225u));   //65535^2
    EXPECT_EQ(hash_utils::offset_to_prime_num(4294967280u), 4294967291u);
}

TEST(hash_utils_death, offset_to_prime_num_past_largest_prime_aborts)
{
    EXPECT_DEATH(hash_utils::offset_to_prime_num(4294967292u), "");
}



//=======================
//----HASH
//=======================
TEST(hash_utils, hash_sdbm_never_returns_empty_key)
{
    EXPECT_NE(hash_utils::hash_sdbm(""), 0u);   //0 is reserved as the empty-slot key
}

TEST(hash_utils, hash_sdbm_is_deterministic)
{
    EXPECT_EQ(hash_utils::hash_sdbm("edera"), hash_utils::hash_sdbm("edera"));
    EXPECT_NE(hash_utils::hash_sdbm("edera"), hash_utils::hash_sdbm("arede"));
}

TEST(hash_utils, hash_sdbm_is_platform_independent)
{
    //reference values computed on unsigned bytes: identical where char is signed (x86) or unsigned (ARM)
    EXPECT_EQ(hash_utils::hash_sdbm("edera"),          723075157u);
    EXPECT_EQ(hash_utils::hash_sdbm("perch\xc3\xa9"), 3819518888u);   //"perché" in UTF-8
}
