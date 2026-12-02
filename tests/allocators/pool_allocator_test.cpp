//
// edera - tests for edera/allocators/pool_allocator.h
//

#include <gtest/gtest.h>

#include <cstdint>
#include <type_traits>

#include "edera/allocators/pool_allocator.h"

using edera::pool_allocator;



namespace {
    struct alignas(32) simd_block { float lanes[8]; };
}



//=======================
//----RESERVE
//=======================
TEST(pool_allocator, reserve_regions)
{
    const pool_allocator::region_layout layouts[] = {
        pool_allocator::layout<char>(3),
        pool_allocator::layout<double>(2),
        pool_allocator::layout<simd_block>(4),
    };
    pool_allocator p;
    p.reserve(layouts, 3);
    EXPECT_EQ(p.numof_regions(), 3u);
    EXPECT_EQ(p.find_region(edera::type_id<double>()), 1u);
    EXPECT_EQ(p.find_region(edera::type_id<int>()), 3u);   //not declared: numof_regions()
    EXPECT_EQ(p.capacity(2), 4u);
    EXPECT_TRUE(p.empty());
    EXPECT_GT(p.allocation_size(), 0u);
}

TEST(pool_allocator, regions_are_aligned)
{
    const pool_allocator::region_layout layouts[] = {
        pool_allocator::layout<char>(3),
        pool_allocator::layout<double>(2),
        pool_allocator::layout<simd_block>(2),
    };
    pool_allocator p;
    p.reserve(layouts, 3);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(p.allocate(1)) % alignof(double), 0u);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(p.allocate(2)) % 32, 0u);
}

TEST(pool_allocator_death, reserve_rejects_bad_layouts)
{
    pool_allocator p;
    const pool_allocator::region_layout twice[] = {pool_allocator::layout<int>(1), pool_allocator::layout<int>(1)};
    EXPECT_DEATH(p.reserve(twice, 2), "MEMORY ERROR");
    const pool_allocator::region_layout empty[] = {pool_allocator::layout<int>(0)};
    EXPECT_DEATH(p.reserve(empty, 1), "MEMORY ERROR");
    const pool_allocator::region_layout huge[] = {pool_allocator::layout<int>(SIZE_MAX / 2)};
    EXPECT_DEATH(p.reserve(huge, 1), "MEMORY ERROR");
}



//=======================
//----ALLOCATE
//=======================
TEST(pool_allocator, allocate_and_deallocate_any_order)
{
    const pool_allocator::region_layout layouts[] = {pool_allocator::layout<int>(3)};
    pool_allocator p;
    p.reserve(layouts, 1);
    int *_a = static_cast<int*>(p.allocate(0));
    int *_b = static_cast<int*>(p.allocate(0));
    int *_c = static_cast<int*>(p.allocate(0));
    EXPECT_EQ(_b, _a + 1);                       //contiguous slots first
    EXPECT_EQ(p.size(0), 3u);

    p.deallocate(0, _b);                         //middle one
    EXPECT_FALSE(p.is_allocated(0, 1));
    EXPECT_EQ(p.allocate(0), _b);                //freed slot reused
    p.deallocate(0, _a);
    p.deallocate(0, _b);
    p.deallocate(0, _c);
    EXPECT_TRUE(p.empty());
}

TEST(pool_allocator, slot_index)
{
    const pool_allocator::region_layout layouts[] = {pool_allocator::layout<double>(4)};
    pool_allocator p;
    p.reserve(layouts, 1);
    p.allocate(0);
    void *_second = p.allocate(0);
    EXPECT_EQ(p.slot_index(0, _second), 1u);
    EXPECT_EQ(p.slot(0, 1), _second);
}

//slot_index() divides by sizeof_type with a multiplication: exact for every size
TEST(pool_allocator, slot_index_for_every_size)
{
    static const char ids[200] = {};   //one distinct address per region
    for(size_t size = 1; size <= 200; ++size){
        const pool_allocator::region_layout layouts[] = {{&ids[size - 1], size, 1, 37}};
        pool_allocator p;
        p.reserve(layouts, 1);
        for(size_t k = 0; k < 37; ++k)
            p.allocate(0);
        for(size_t k = 0; k < 37; ++k)
            ASSERT_EQ(p.slot_index(0, p.slot(0, k)), k) << "size " << size;
    }
}

//12 = 3 << 2: offset 4 or 8 passes the low bits test, the index check must catch it
TEST(pool_allocator_death, slot_index_rejects_inside_of_odd_sized_slot)
{
    struct twelve{ int a[3]; };
    const pool_allocator::region_layout layouts[] = {pool_allocator::layout<twelve>(1000)};
    pool_allocator p;
    p.reserve(layouts, 1);
    for(int k = 0; k < 1000; ++k)
        p.allocate(0);
    char *_slot = static_cast<char*>(p.slot(0, 500));
    EXPECT_DEATH(p.slot_index(0, _slot + 4), "MEMORY ERROR");
    EXPECT_DEATH(p.slot_index(0, _slot + 8), "MEMORY ERROR");
    EXPECT_DEATH(p.slot_index(0, _slot + 2), "MEMORY ERROR");
    EXPECT_EQ(p.slot_index(0, _slot + 12), 501u);
}

TEST(pool_allocator_death, deallocate_index_checks)
{
    const pool_allocator::region_layout layouts[] = {pool_allocator::layout<int>(2)};
    pool_allocator p;
    p.reserve(layouts, 1);
    void *_a = p.allocate(0);
    EXPECT_DEATH(p.deallocate_index(0, 1), "MEMORY ERROR");   //not allocated
    EXPECT_DEATH(p.deallocate_index(0, 2), "MEMORY ERROR");   //outside
    p.deallocate_index(0, p.slot_index(0, _a));
    EXPECT_TRUE(p.empty());
}

TEST(pool_allocator_death, allocate_and_deallocate_checks)
{
    const pool_allocator::region_layout layouts[] = {pool_allocator::layout<int>(1)};
    pool_allocator p;
    p.reserve(layouts, 1);
    void *_a = p.allocate(0);
    EXPECT_DEATH(p.allocate(0), "MEMORY ERROR");       //region full
    EXPECT_DEATH(p.allocate(1), "MEMORY ERROR");       //no such region

    int outside = 0;
    EXPECT_DEATH(p.deallocate(0, &outside), "MEMORY ERROR");                                   //not a slot
    EXPECT_DEATH(p.deallocate(0, static_cast<char*>(_a) + 1), "MEMORY ERROR");                 //not a slot start
    p.deallocate(0, _a);
    EXPECT_DEATH(p.deallocate(0, _a), "MEMORY ERROR");                                         //double deallocate
}



//=======================
//----RESET & MOVE
//=======================
TEST(pool_allocator, reset_frees_every_slot)
{
    const pool_allocator::region_layout layouts[] = {pool_allocator::layout<int>(2)};
    pool_allocator p;
    p.reserve(layouts, 1);
    p.allocate(0);
    p.allocate(0);
    p.reset();
    EXPECT_TRUE(p.empty());
    EXPECT_EQ(p.capacity(0), 2u);
}

TEST(pool_allocator, move_keeps_slots_in_place)
{
    const pool_allocator::region_layout layouts[] = {pool_allocator::layout<int>(2)};
    pool_allocator a;
    a.reserve(layouts, 1);
    int *_x = static_cast<int*>(a.allocate(0));
    *_x = 42;

    pool_allocator b(std::move(a));
    EXPECT_EQ(b.size(0), 1u);
    EXPECT_EQ(*_x, 42);
    EXPECT_EQ(a.numof_regions(), 0u);

    pool_allocator c;
    c = std::move(b);
    EXPECT_EQ(c.slot_index(0, _x), 0u);
}

TEST(pool_allocator, copy_is_forbidden)
{
    static_assert(!std::is_copy_constructible<pool_allocator>::value, "");
    static_assert(!std::is_copy_assignable<pool_allocator>::value, "");
}
