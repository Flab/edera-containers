//
// edera - tests for edera/memory/memory.h
//

#include <gtest/gtest.h>

#include "edera/memory/memory.h"

using edera::mem;



//=======================
//----ALLOCATION
//=======================
TEST(mem, allocate_returns_usable_memory)
{
    void *_ptr = mem::allocate(64);
    ASSERT_NE(_ptr, nullptr);
    std::memset(_ptr, 0xab, 64);
    mem::deallocate(_ptr);
}

TEST(mem, allocate_align_respects_alignment)
{
    for (size_t align : {1, 2, 8, 16, 64, 4096}) {
        void *_ptr = mem::allocate_align(100, align);
        ASSERT_NE(_ptr, nullptr);
        EXPECT_EQ(reinterpret_cast<uintptr_t>(_ptr) % align, 0u) << "align " << align;
        std::memset(_ptr, 0xab, 100);
        mem::deallocate_align(_ptr);
    }
}

TEST(mem_death, allocate_align_rejects_non_power_of_two)
{
    EXPECT_DEATH(mem::allocate_align(16, 3), "MEMORY ERROR");
}

TEST(mem_death, allocate_align_rejects_alignment_over_offset_range)
{
    EXPECT_DEATH(mem::allocate_align(16, size_t(1) << 17), "MEMORY ERROR");
}

TEST(mem_death, deallocate_rejects_nullptr)
{
    EXPECT_DEATH(mem::deallocate(nullptr), "MEMORY ERROR");
    EXPECT_DEATH(mem::deallocate_align(nullptr), "MEMORY ERROR");
}

TEST(mem_death, allocate_align_rejects_size_wrap_around)
{
    EXPECT_DEATH(mem::allocate_align(SIZE_MAX - 8, 64), "MEMORY ERROR");   //size + header would wrap
}



//=======================
//----SIZE ARITHMETIC
//=======================
TEST(mem, checked_add_and_mul)
{
    EXPECT_EQ(mem::checked_add(3, 4), 7u);
    EXPECT_EQ(mem::checked_mul(3, 4), 12u);
    EXPECT_EQ(mem::checked_add(SIZE_MAX - 1, 1), SIZE_MAX);
    EXPECT_EQ(mem::checked_mul(SIZE_MAX, 1), SIZE_MAX);
}

TEST(mem_death, checked_add_and_mul_reject_overflow)
{
    EXPECT_DEATH(mem::checked_add(SIZE_MAX, 1), "MEMORY ERROR");
    EXPECT_DEATH(mem::checked_mul(SIZE_MAX / 2, 3), "MEMORY ERROR");
}



//=======================
//----POINTER UTILS
//=======================
TEST(mem, ptr_offset_and_distance)
{
    char buffer[32];
    void *_fwd = mem::ptr_offset_forward(buffer, 10);
    EXPECT_EQ(_fwd, buffer + 10);
    EXPECT_EQ(mem::ptr_offset_backward(_fwd, 4), buffer + 6);
    EXPECT_EQ(mem::uintptr_distance(buffer, buffer + 32), 32u);
}

TEST(mem, ptr_offset_of_nullptr)
{
    EXPECT_EQ(mem::ptr_offset_forward (nullptr, 0), nullptr);   //must not be declared returns_nonnull
    EXPECT_EQ(mem::ptr_offset_backward(nullptr, 0), nullptr);
}

TEST(mem, ptr_compare)
{
    char buffer[2];
    EXPECT_TRUE (mem::ptr_isequal       (buffer, buffer));
    EXPECT_TRUE (mem::ptr_isless        (buffer, buffer + 1));
    EXPECT_TRUE (mem::ptr_islssequal    (buffer, buffer));
    EXPECT_TRUE (mem::ptr_isgreater     (buffer + 1, buffer));
    EXPECT_TRUE (mem::ptr_isgreaterequal(buffer + 1, buffer + 1));
    EXPECT_FALSE(mem::ptr_isless        (buffer + 1, buffer));
}

TEST(mem, align_ptr_rounds_up)
{
    alignas(64) char buffer[128];
    char *_aligned = mem::align_ptr<char>(buffer + 1, 64);
    EXPECT_EQ(_aligned, buffer + 64);
    EXPECT_EQ(mem::align_ptr<char>(buffer, 64), buffer);
}



//=======================
//----EDERA_MEM_ASSERT
//=======================
TEST(mem_assert, binds_correctly_inside_if_else)
{
    int value = 0;
    bool never = false;
    if (never)
        EDERA_MEM_ASSERT(value == 0);
    else
        value = 1;
    EXPECT_EQ(value, 1);
}

TEST(mem_assert_death, aborts_and_reports_expression)
{
    EXPECT_DEATH(EDERA_MEM_ASSERT(1 == 2), "EXPRESSION.*1 == 2");
}



//=======================
//----EDERA_DEBUG_ASSERT
//=======================
TEST(debug_assert, does_not_evaluate_when_disabled)
{
    int calls = 0;
    auto count = [&calls](){ ++calls; return true; };
    EDERA_DEBUG_ASSERT(count());
#if defined(EDERA_DEBUG) && EDERA_DEBUG
    EXPECT_EQ(calls, 1);   //Debug: evaluated
#else
    EXPECT_EQ(calls, 0);   //Release: compiled but not evaluated
#endif
}

#if defined(EDERA_DEBUG) && EDERA_DEBUG
TEST(debug_assert_death, aborts_in_debug)
{
    EXPECT_DEATH(EDERA_DEBUG_ASSERT(1 == 2), "MEMORY ERROR");
}
#endif

