//
// edera - tests for edera/allocators/queue_allocator.h
//

#include <gtest/gtest.h>

#include <string>

#include "edera/allocators/queue_allocator.h"

using edera::queue_allocator;



//=======================
//----ALLOCATE
//=======================
TEST(queue_allocator, allocate_fills_exactly)
{
    queue_allocator q;
    q.reserve(16, 16);
    q.allocate(8);
    q.allocate(8);
    EXPECT_TRUE(q.full());
    EXPECT_EQ(q.used_space(), 16u);
}

TEST(queue_allocator_death, allocate_rejects_overflow)
{
    queue_allocator q;
    q.reserve(16, 16);
    q.allocate(8);
    EXPECT_DEATH(q.allocate(64), "MEMORY ERROR");
}

TEST(queue_allocator_death, allocate_rejects_size_wrap_around)
{
    queue_allocator q;
    q.reserve(16, 16);
    q.allocate(8);
    EXPECT_DEATH(q.allocate(SIZE_MAX - 3), "MEMORY ERROR");
}

TEST(queue_allocator_death, allocate_without_reserve)
{
    queue_allocator q;
    EXPECT_DEATH(q.allocate(8), "MEMORY ERROR");
}



//=======================
//----DEALLOCATE
//=======================
TEST(queue_allocator, deallocate_from_front)
{
    queue_allocator q;
    q.reserve(32, 16);
    *static_cast<int*>(q.allocate(sizeof(int))) = 1;
    *static_cast<int*>(q.allocate(sizeof(int))) = 2;
    q.deallocate(sizeof(int));
    EXPECT_EQ(q.used_space(), sizeof(int));
    EXPECT_EQ(*static_cast<int*>(q.data()), 2);
}

TEST(queue_allocator, deallocate_on_empty_is_noop)
{
    queue_allocator q;
    q.reserve(32, 16);
    q.deallocate(8);
    EXPECT_EQ(q.used_space(), 0u);
}

TEST(queue_allocator_death, deallocate_rejects_more_than_used)
{
    queue_allocator q;
    q.reserve(32, 16);
    q.allocate(8);
    EXPECT_DEATH(q.deallocate(64), "MEMORY ERROR");
}



//=======================
//----EMPTY & REUSE
//=======================
TEST(queue_allocator, empty_after_dealloc)
{
    queue_allocator never_reserved;
    EXPECT_TRUE(never_reserved.empty());

    queue_allocator q;
    q.reserve(32, 16);
    EXPECT_TRUE(q.empty());
    q.allocate(8);
    EXPECT_FALSE(q.empty());
    q.deallocate(8);
    EXPECT_TRUE(q.empty());
}

TEST(queue_allocator, buffer_is_reused_when_emptied)
{
    queue_allocator q;
    q.reserve(16, 16);
    for (int i = 0; i < 1000; ++i) {
        *static_cast<int*>(q.allocate(8)) = i;
        q.deallocate(8);
    }
    EXPECT_TRUE(q.empty());
}

TEST(queue_allocator, partial_dealloc_does_not_reset)
{
    queue_allocator q;
    q.reserve(16, 16);
    void *_first = q.allocate(8);
    q.allocate(8);
    q.deallocate(8);
    EXPECT_EQ(q.used_space(), 8u);
    q.deallocate(8);
    EXPECT_EQ(q.data(), _first);   //emptied: back to the start of the buffer
}



//=======================
//----COPY & MOVE
//=======================
TEST(queue_allocator, copy_and_move_of_empty)
{
    queue_allocator empty_src;
    queue_allocator moved(std::move(empty_src));
    EXPECT_EQ(moved.capacity(), 0u);

    queue_allocator empty_copy_src;
    queue_allocator copied(empty_copy_src, 16);
    EXPECT_EQ(copied.capacity(), 0u);

    queue_allocator full;
    full.reserve(32, 16);
    full.move_from(std::move(empty_copy_src));
    EXPECT_EQ(full.capacity(), 0u);
}

TEST(queue_allocator, copy_preserves_front)
{
    queue_allocator src;
    src.reserve(32, 16);
    *static_cast<int*>(src.allocate(sizeof(int))) = 1;
    *static_cast<int*>(src.allocate(sizeof(int))) = 42;
    src.deallocate(sizeof(int));

    queue_allocator dst(src, 16);
    EXPECT_EQ(dst.capacity(), 32u);
    EXPECT_EQ(dst.used_space(), sizeof(int));
    EXPECT_EQ(*static_cast<int*>(dst.data()), 42);

    queue_allocator moved(std::move(src));
    EXPECT_EQ(*static_cast<int*>(moved.data()), 42);
    EXPECT_EQ(src.capacity(), 0u);
}

TEST(queue_allocator, self_copy_and_self_move_keep_data)
{
    queue_allocator q;
    q.reserve(16, 16);
    *static_cast<int*>(q.allocate(sizeof(int))) = 42;
    queue_allocator &_same = q;

    q.copy(_same, 16);
    EXPECT_EQ(*static_cast<int*>(q.data()), 42);

    q.move_from(std::move(_same));
    EXPECT_EQ(q.used_space(), sizeof(int));
    EXPECT_EQ(*static_cast<int*>(q.data()), 42);
}



//=======================
//----MEMORY LOG
//=======================
TEST(queue_allocator, memory_log_reports_reusable_free_space)
{
    queue_allocator q;
    q.reserve(32, 16);
    q.allocate(16);
    q.allocate(8);
    q.deallocate(16);

    testing::internal::CaptureStdout();
    q.memory_log();
    const std::string out = testing::internal::GetCapturedStdout();
    EXPECT_NE(out.find("bytes used: 8"), std::string::npos);
    EXPECT_NE(out.find("bytes free: 8"), std::string::npos);
}
