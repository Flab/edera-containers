//
// edera - tests for edera/allocators/linear_allocator.h
//

#include <gtest/gtest.h>

#include <type_traits>

#include "edera/allocators/linear_allocator.h"

using edera::linear_allocator;
using edera::mem;



//=======================
//----RESERVE
//=======================
TEST(linear_allocator, default_is_empty)
{
    linear_allocator a;
    EXPECT_EQ(a.capacity(), 0u);
    EXPECT_EQ(a.data(), nullptr);
}

TEST(linear_allocator, data_offset_on_empty_is_nullptr)
{
    linear_allocator a;
    EXPECT_EQ(a.data(0), nullptr);
}

TEST(linear_allocator, reserve_is_aligned)
{
    linear_allocator a;
    a.reserve(64, 64);
    EXPECT_EQ(a.capacity(), 64u);
    EXPECT_EQ(a.current_offset(), 0u);
    EXPECT_TRUE(a.empty());
    EXPECT_EQ(reinterpret_cast<uintptr_t>(a.data()) % 64, 0u);
}



//=======================
//----ALLOCATE
//=======================
TEST(linear_allocator, allocate_fills_exactly)
{
    linear_allocator a;
    a.reserve(16, 16);
    void *_first  = a.allocate(8);
    void *_second = a.allocate(8);
    EXPECT_EQ(_first, a.data());
    EXPECT_EQ(_second, a.data(8));
    EXPECT_TRUE(a.full());
}

TEST(linear_allocator_death, allocate_rejects_overflow)
{
    linear_allocator a;
    a.reserve(16, 16);
    a.allocate(8);
    EXPECT_DEATH(a.allocate(64), "MEMORY ERROR");
    EXPECT_DEATH(a.allocate(9),  "MEMORY ERROR");
}

TEST(linear_allocator_death, allocate_rejects_size_wrap_around)
{
    linear_allocator a;
    a.reserve(16, 16);
    a.allocate(8);
    EXPECT_DEATH(a.allocate(SIZE_MAX - 3), "MEMORY ERROR");   //8 + (SIZE_MAX-3) would wrap to 4
}

TEST(linear_allocator_death, allocate_without_reserve)
{
    linear_allocator a;
    EXPECT_DEATH(a.allocate(8), "MEMORY ERROR");
}

TEST(linear_allocator, allocate_aligned)
{
    linear_allocator a;
    a.reserve(256, 64);
    a.allocate(1);
    void *_d = a.allocate(sizeof(double), alignof(double));
    EXPECT_EQ(reinterpret_cast<uintptr_t>(_d) % alignof(double), 0u);
    EXPECT_EQ(a.current_offset(), 8u + sizeof(double));   //1 byte + 7 padding + 8

    void *_c = a.allocate(1, 32);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(_c) % 32, 0u);

    void *_n = a.allocate(1, 1);                           //alignment 1: no padding
    EXPECT_EQ(_n, mem::ptr_offset_forward(_c, 1));
}

TEST(linear_allocator_death, allocate_aligned_checks)
{
    linear_allocator a;
    a.reserve(16, 16);
    a.allocate(1);
    EXPECT_DEATH(a.allocate(8, 3),  "MEMORY ERROR");          //not a power of 2
    EXPECT_DEATH(a.allocate(8, 16), "MEMORY ERROR");          //padding to 16 leaves no room
    EXPECT_DEATH(a.allocate(SIZE_MAX - 3, 8), "MEMORY ERROR");
}



//=======================
//----DEALLOCATE
//=======================
TEST(linear_allocator, deallocate_exact)
{
    linear_allocator a;
    a.reserve(16, 16);
    a.allocate(8);
    a.deallocate(8);
    EXPECT_EQ(a.current_offset(), 0u);
}

TEST(linear_allocator, deallocate_on_empty_is_noop)
{
    linear_allocator a;
    a.reserve(16, 16);
    a.deallocate(8);
    EXPECT_EQ(a.current_offset(), 0u);
}

TEST(linear_allocator_death, deallocate_rejects_more_than_used)
{
    linear_allocator a;
    a.reserve(16, 16);
    a.allocate(8);
    EXPECT_DEATH(a.deallocate(64), "MEMORY ERROR");
}



//=======================
//----COPY & MOVE
//=======================
TEST(linear_allocator, copy_and_move_of_empty)
{
    linear_allocator empty_src;
    linear_allocator moved(std::move(empty_src));
    EXPECT_EQ(moved.capacity(), 0u);

    linear_allocator empty_copy_src;
    linear_allocator copied(empty_copy_src, 16);
    EXPECT_EQ(copied.capacity(), 0u);
}

TEST(linear_allocator, copy_and_move_of_empty_onto_full)
{
    linear_allocator empty_src;
    linear_allocator a;
    a.reserve(32, 16);
    a.copy(empty_src, 16);
    EXPECT_EQ(a.capacity(), 0u);

    linear_allocator b;
    b.reserve(32, 16);
    b.move_from(std::move(empty_src));
    EXPECT_EQ(b.capacity(), 0u);
}

TEST(linear_allocator, copy_preserves_data)
{
    linear_allocator src;
    src.reserve(32, 16);
    *static_cast<int*>(src.allocate(sizeof(int))) = 42;

    linear_allocator dst(src, 16);
    EXPECT_EQ(dst.capacity(), 32u);
    EXPECT_EQ(dst.current_offset(), sizeof(int));
    EXPECT_EQ(*static_cast<int*>(dst.data()), 42);
    EXPECT_NE(dst.data(), src.data());
}

TEST(linear_allocator, move_transfers_data)
{
    linear_allocator src;
    src.reserve(32, 16);
    *static_cast<int*>(src.allocate(sizeof(int))) = 42;

    linear_allocator dst(std::move(src));
    EXPECT_EQ(dst.capacity(), 32u);
    EXPECT_EQ(*static_cast<int*>(dst.data()), 42);
    EXPECT_EQ(src.capacity(), 0u);
}

TEST(linear_allocator, self_copy_and_self_move_keep_data)
{
    linear_allocator a;
    a.reserve(16, 16);
    *static_cast<int*>(a.allocate(sizeof(int))) = 42;
    linear_allocator &_same = a;

    a.copy(_same, 16);
    EXPECT_EQ(a.capacity(), 16u);
    EXPECT_EQ(*static_cast<int*>(a.data()), 42);

    a.move_from(std::move(_same));
    EXPECT_EQ(a.capacity(), 16u);
    EXPECT_EQ(*static_cast<int*>(a.data()), 42);
}

TEST(linear_allocator, implicit_copy_is_disabled)
{
    static_assert(!std::is_copy_constructible<linear_allocator>::value, "copy needs an explicit alignment");
}



//=======================
//----EXPAND & CLEAR
//=======================
TEST(linear_allocator, expand_on_empty_reserves)
{
    linear_allocator a;
    a.expand(64, 16);
    EXPECT_EQ(a.capacity(), 64u);
}

TEST(linear_allocator, expand_preserves_data)
{
    linear_allocator a;
    a.reserve(16, 16);
    *static_cast<int*>(a.allocate(sizeof(int))) = 42;
    a.expand(32, 16);
    EXPECT_EQ(a.capacity(), 48u);
    EXPECT_EQ(a.current_offset(), sizeof(int));
    EXPECT_EQ(*static_cast<int*>(a.data()), 42);
}

TEST(linear_allocator_death, expand_rejects_size_wrap_around)
{
    linear_allocator a;
    a.reserve(16, 16);
    EXPECT_DEATH(a.expand(SIZE_MAX - 3, 16), "MEMORY ERROR");
}

TEST(linear_allocator, clear_and_remove)
{
    linear_allocator a;
    a.reserve(16, 16);
    a.allocate(8);
    a.clear();
    EXPECT_TRUE(a.empty());
    EXPECT_EQ(a.capacity(), 16u);

    a.remove();
    EXPECT_EQ(a.capacity(), 0u);
    EXPECT_EQ(a.data(), nullptr);
}
