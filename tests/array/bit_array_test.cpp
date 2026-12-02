//
// edera - tests for edera/array/bit_array.h
//

#include <gtest/gtest.h>

#include <thread>
#include <type_traits>

#include "edera/array/bit_array.h"

using edera::bit_array;



namespace {

    //one bit per element: N bits take ceil(N / 8) bytes
    static_assert(sizeof(bit_array<1024>) == 128);
    static_assert(sizeof(bit_array<9>) == 2);
    static_assert(sizeof(bit_array<8>) == 1);
    static_assert(bit_array<17>::k_bytes == 3);

    //the whole API works at compile time
    constexpr bit_array<12> make_pattern()
    {
        bit_array<12> b;
        b.fill();
        b.clear_bit(0);
        b.clear();
        b.set_bit(5);
        b.set_bit(11);
        b.set_byte(0, 0x80);   //bit 0 on, bits 1..7 off (bit 5 too)
        return b;
    }
    constexpr bit_array<12> k_pattern = make_pattern();
    static_assert(k_pattern[0] == 1 && k_pattern[5] == 0 && k_pattern[11] == 1);
    static_assert(k_pattern == make_pattern());
    static_assert(k_pattern != bit_array<12>{});

    TEST(bit_array, set_byte_last_valid_byte)
    {
        bit_array<12> b;   //2 bytes

        b.set_byte(1, 0xF0);   //bits 8..11 are the high nibble of byte 1

        for(size_t i = 0; i < 8; ++i)
            EXPECT_EQ(b[i], 0);
        for(size_t i = 8; i < 12; ++i)
            EXPECT_EQ(b[i], 1);
    }

    TEST(bit_array, clear_bit_turns_off_only_that_bit)
    {
        bit_array<8> b;
        b.set_bit(0);
        b.set_bit(1);
        b.set_bit(2);

        b.clear_bit(0);

        EXPECT_EQ(b[0], 0);
        EXPECT_EQ(b[1], 1);
        EXPECT_EQ(b[2], 1);
        for(size_t i = 3; i < 8; ++i)
            EXPECT_EQ(b[i], 0);
    }

    TEST(bit_array, clear_bit_in_middle_of_byte)
    {
        bit_array<16> b;
        for(size_t i = 8; i < 16; ++i)
            b.set_bit(i);

        b.clear_bit(13);

        for(size_t i = 8; i < 16; ++i)
            EXPECT_EQ(b[i], i == 13 ? 0 : 1) << "bit " << i;
    }

    TEST(bit_array, compare_const_arrays)
    {
        bit_array<12> x;
        bit_array<12> y;
        x.set_bit(3);
        y.set_bit(3);
        const bit_array<12> &a = x;
        const bit_array<12> &b = y;

        EXPECT_TRUE(a == b);
        EXPECT_FALSE(a != b);

        y.set_bit(11);

        EXPECT_FALSE(a == b);
        EXPECT_TRUE(a != b);
    }

    //bits past N in the last byte never turn on: == compares only real bits
    TEST(bit_array, set_byte_on_last_byte_keeps_padding_off)
    {
        bit_array<12> a;
        bit_array<12> b;
        a.set_byte(1, 0xFF);   //only bits 8..11 exist in byte 1
        for(size_t i = 8; i < 12; ++i)
            b.set_bit(i);

        EXPECT_TRUE(a == b);
    }

    TEST(bit_array, fill_matches_setting_every_bit)
    {
        bit_array<13> a;
        bit_array<13> b;
        a.fill();
        for(size_t i = 0; i < 13; ++i)
            b.set_bit(i);

        EXPECT_TRUE(a == b);

        bit_array<16> c;   //N multiple of 8: last byte full
        c.fill();
        for(size_t i = 0; i < 16; ++i)
            EXPECT_EQ(c[i], 1);
    }

    TEST(bit_array, clear_turns_everything_off)
    {
        bit_array<20> a;
        a.fill();

        a.clear();

        EXPECT_TRUE(a == bit_array<20>{});
    }

    //N must be deducible with the same type as std::bitset / karray (size_t)
    template <size_t N>
    size_t deduced_bits(const bit_array<N>&)
    {
        return N;
    }

    TEST(bit_array, size_is_deducible_as_size_t)
    {
        bit_array<33> a;

        EXPECT_EQ(deduced_bits(a), 33u);
    }

    TEST(bit_array_death, index_out_of_range_aborts)
    {
        bit_array<12> b;   //12 bits, 2 bytes
        const bit_array<12> &c = b;

        EXPECT_DEATH(b.set_bit(12), "MEMORY ERROR");
        EXPECT_DEATH(b.clear_bit(12), "MEMORY ERROR");
        EXPECT_DEATH((void)c[12], "MEMORY ERROR");
        EXPECT_DEATH(b.set_byte(2, 0xff), "MEMORY ERROR");
    }



    //===============
    //----LAYOUT
    //===============
    static_assert(std::is_trivially_copyable_v<bit_array<100>>);
    static_assert(bit_array<37>{}.size() == 37);
    static_assert(bit_array<37>::k_bytes == 5);



    //===================
    //----CONSTRUCTION
    //===================
    TEST(bit_array, default_is_all_zero)
    {
        bit_array<37> b;

        for(size_t i = 0; i < b.size(); ++i)
            EXPECT_EQ(b[i], 0) << "bit " << i;
    }

    TEST(bit_array, copy_is_independent)
    {
        bit_array<37> a;
        a.set_bit(36);
        bit_array<37> b(a);

        b.clear_bit(36);
        b.set_bit(0);

        EXPECT_EQ(a[36], 1);
        EXPECT_EQ(a[0], 0);
        EXPECT_EQ(b[36], 0);
        EXPECT_EQ(b[0], 1);
    }



    //=================
    //----SINGLE BITS
    //=================
    //every bit alone: set turns on only that bit, clear turns off only that bit
    TEST(bit_array, every_bit_is_independent)
    {
        constexpr size_t n = 37;
        for(size_t bit = 0; bit < n; ++bit){
            bit_array<n> b;
            b.set_bit(bit);
            for(size_t i = 0; i < n; ++i)
                ASSERT_EQ(b[i], i == bit ? 1 : 0) << "set " << bit << ", read " << i;

            b.fill();
            b.clear_bit(bit);
            for(size_t i = 0; i < n; ++i)
                ASSERT_EQ(b[i], i == bit ? 0 : 1) << "clear " << bit << ", read " << i;
        }//-
    }

    TEST(bit_array, set_and_clear_are_idempotent)
    {
        bit_array<10> b;

        b.set_bit(9);
        b.set_bit(9);
        EXPECT_EQ(b[9], 1);

        b.clear_bit(9);
        b.clear_bit(9);
        EXPECT_EQ(b[9], 0);
        EXPECT_TRUE(b == bit_array<10>{});
    }

    static_assert(std::is_same_v<decltype(bit_array<8>{}[0]), bool>);

    TEST(bit_array, operator_index_returns_0_or_1)
    {
        bit_array<8> b;
        b.set_bit(7);   //lowest bit of the byte: mask 0x01

        EXPECT_EQ(b[7], 1);
        b.set_bit(0);   //highest bit: mask 0x80, must still read as 1
        EXPECT_EQ(b[0], 1);
    }



    //=================
    //----BYTES
    //=================
    TEST(bit_array, set_byte_bit_order_is_msb_first)
    {
        bit_array<16> b;

        b.set_byte(0, 0xA5);   //1010 0101

        const uint8_t expected[8] = {1, 0, 1, 0, 0, 1, 0, 1};
        for(size_t i = 0; i < 8; ++i)
            EXPECT_EQ(b[i], expected[i]) << "bit " << i;
        for(size_t i = 8; i < 16; ++i)
            EXPECT_EQ(b[i], 0);
    }

    TEST(bit_array, set_byte_overwrites_whole_byte)
    {
        bit_array<16> b;
        b.fill();

        b.set_byte(1, 0x00);

        for(size_t i = 0; i < 8; ++i)
            EXPECT_EQ(b[i], 1);
        for(size_t i = 8; i < 16; ++i)
            EXPECT_EQ(b[i], 0);
    }



    //=================
    //----COMPARE
    //=================
    TEST(bit_array, compare_detects_last_bit)
    {
        bit_array<37> a;
        bit_array<37> b;
        a.fill();
        b.fill();
        EXPECT_TRUE(a == b);

        b.clear_bit(36);

        EXPECT_TRUE(a != b);
    }

    TEST(bit_array, fill_then_set_byte_full_equals_fill)
    {
        bit_array<13> a;
        bit_array<13> b;
        a.fill();
        b.set_byte(0, 0xFF);
        b.set_byte(1, 0xFF);   //only bits 8..12 kept

        EXPECT_TRUE(a == b);
    }



    //=====================
    //----THREAD SAFETY
    //=====================
    //bits of different bytes from different threads, no lock: must be race-free (run under TSan)
    TEST(bit_array_threads, different_bytes_without_lock)
    {
        bit_array<16> b;
        constexpr int k_loops = 100000;

        std::thread t0([&b]{ for(int i = 0; i < k_loops; ++i){ b.set_bit(1); b.clear_bit(1); } });
        std::thread t1([&b]{ for(int i = 0; i < k_loops; ++i){ b.set_bit(9); b.clear_bit(9); } });
        t0.join();
        t1.join();

        EXPECT_TRUE(b == bit_array<16>{});
    }

}//{}
