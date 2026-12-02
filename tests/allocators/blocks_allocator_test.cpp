//
// edera - tests for edera/allocators/blocks_allocator.h
//

#include <gtest/gtest.h>

#include <cstddef>
#include <type_traits>

#include "edera/allocators/blocks_allocator.h"

using edera::blocks_allocator;



//=======================
//----RESERVE
//=======================
TEST(blocks_allocator, reserve_twice_restarts)
{
    blocks_allocator b;
    b.reserve(64);
    b.allocate_block(16);
    b.reserve(128);
    EXPECT_EQ(b.capacity(), 128u);
    EXPECT_EQ(b.offset(), 0u);
}

TEST(blocks_allocator, reserve_is_cache_line_aligned)
{
    blocks_allocator b;
    b.reserve(64);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(b.data(0)) % EDERA_CACHE_LINE_SIZE, 0u);
}

TEST(blocks_allocator, data_offset_on_empty_is_nullptr)
{
    blocks_allocator b;
    EXPECT_EQ(b.data(0), nullptr);
}



//=======================
//----EXPAND
//=======================
TEST(blocks_allocator, expand_on_empty_reserves)
{
    blocks_allocator b;
    b.expand(64);
    EXPECT_EQ(b.capacity(), 64u);
}

TEST(blocks_allocator, expand_keeps_blocks_valid)
{
    blocks_allocator b;
    b.reserve(64);
    blocks_allocator::block_info blk = b.allocate_block(16);
    *static_cast<int*>(blk.data()) = 42;

    b.expand(32);
    EXPECT_EQ(b.capacity(), 96u);
    EXPECT_EQ(b.offset(), 16u);
    EXPECT_EQ(*static_cast<int*>(blk.data()), 42);   //blocks store offsets, not pointers
}

TEST(blocks_allocator_death, data_of_unallocated_block)
{
    blocks_allocator::block_info blk;   //default: no allocator
    EXPECT_DEATH(blk.data(), "MEMORY ERROR");
}

TEST(blocks_allocator_death, expand_rejects_size_wrap_around)
{
    blocks_allocator b;
    b.reserve(64);
    EXPECT_DEATH(b.expand(SIZE_MAX - 3), "MEMORY ERROR");
}



//=======================
//----ALLOCATE BLOCK
//=======================
TEST(blocks_allocator, allocate_block_offsets)
{
    blocks_allocator b;
    b.reserve(16);
    blocks_allocator::block_info x = b.allocate_block(8, 8);   //alignment 8: contiguous blocks
    blocks_allocator::block_info y = b.allocate_block(8, 8);
    EXPECT_EQ(x.offset, 0u);
    EXPECT_EQ(y.offset, 8u);
    EXPECT_EQ(x.capacity, 8u);
    EXPECT_FALSE(x.is_empty());
    EXPECT_EQ(b.offset(), 16u);
}

TEST(blocks_allocator, allocate_block_is_aligned_by_default)
{
    blocks_allocator b;
    b.reserve(128);
    b.allocate_block(3);
    blocks_allocator::block_info d = b.allocate_block(sizeof(double));
    EXPECT_EQ(d.offset % alignof(std::max_align_t), 0u);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(d.data()) % alignof(double), 0u);
    *static_cast<double*>(d.data()) = 1.0;   //UBSan: no misaligned store
}

TEST(blocks_allocator, allocate_block_custom_alignment)
{
    blocks_allocator b;
    b.reserve(256);
    b.allocate_block(1, 1);
    blocks_allocator::block_info x = b.allocate_block(1, 1);
    EXPECT_EQ(x.offset, 1u);                  //alignment 1: no padding
    blocks_allocator::block_info y = b.allocate_block(8, 64);
    EXPECT_EQ(y.offset, 64u);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(y.data()) % 64, 0u);
}

TEST(blocks_allocator, aligned_size_gives_exact_reserve)
{
    static_assert(blocks_allocator::aligned_size(0,  16) ==  0, "");
    static_assert(blocks_allocator::aligned_size(1,  16) == 16, "");
    static_assert(blocks_allocator::aligned_size(16, 16) == 16, "");
    static_assert(blocks_allocator::aligned_size(17, 16) == 32, "");

    blocks_allocator b;
    b.reserve(blocks_allocator::aligned_size(12) + blocks_allocator::aligned_size(40));
    b.allocate_block(12);
    b.allocate_block(40);                     //fits exactly after the padding
    EXPECT_EQ(b.offset(), b.capacity() - (blocks_allocator::aligned_size(40) - 40));
}

TEST(blocks_allocator_death, allocate_block_padding_over_capacity)
{
    blocks_allocator b;
    b.reserve(12 + 40);                       //no room for the padding
    b.allocate_block(12);
    EXPECT_DEATH(b.allocate_block(40), "MEMORY ERROR");
}

TEST(blocks_allocator_death, allocate_block_rejects_bad_alignment)
{
    blocks_allocator b;
    b.reserve(256);
    EXPECT_DEATH(b.allocate_block(8, 3),   "MEMORY ERROR");   //not a power of 2
    EXPECT_DEATH(b.allocate_block(8, 128), "MEMORY ERROR");   //over the buffer alignment
}

TEST(blocks_allocator_death, allocate_block_when_full)
{
    blocks_allocator b;
    b.reserve(16);
    b.allocate_block(16);
    EXPECT_DEATH(b.allocate_block(8), "MEMORY ERROR");
}

TEST(blocks_allocator_death, allocate_block_over_capacity)
{
    blocks_allocator b;
    b.reserve(16);
    EXPECT_DEATH(b.allocate_block(24), "MEMORY ERROR");
}

TEST(blocks_allocator_death, allocate_block_rejects_size_wrap_around)
{
    blocks_allocator b;
    b.reserve(16);
    b.allocate_block(8);
    EXPECT_DEATH(b.allocate_block(SIZE_MAX - 3), "MEMORY ERROR");
}

TEST(blocks_allocator_death, allocate_block_without_reserve)
{
    blocks_allocator b;
    EXPECT_DEATH(b.allocate_block(8), "MEMORY ERROR");
}



//=======================
//----COPY & MOVE
//=======================
TEST(blocks_allocator, copy_and_move_are_disabled)
{
    static_assert(!std::is_copy_constructible<blocks_allocator>::value, "");
    static_assert(!std::is_move_constructible<blocks_allocator>::value, "");
}
