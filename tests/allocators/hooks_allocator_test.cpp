//
// edera - tests for edera/allocators/hooks_allocator.h
//

#include <gtest/gtest.h>

#include <type_traits>

#include "edera/allocators/hooks_allocator.h"

using edera::hooks_allocator;
using node = edera::hooks_allocator::node;



//=======================
//----LAYOUT
//=======================
TEST(hooks_allocator_node, fits_one_cache_line)
{
    static_assert(sizeof(node)  == EDERA_CACHE_LINE_SIZE, "");
    static_assert(alignof(node) == EDERA_CACHE_LINE_SIZE, "");
}

TEST(hooks_allocator, copy_and_move_are_disabled)
{
    static_assert(!std::is_copy_constructible<hooks_allocator>::value, "");
    static_assert(!std::is_move_constructible<hooks_allocator>::value, "");
    static_assert(!std::is_copy_constructible<node>::value, "");
    static_assert(!std::is_move_constructible<node>::value, "");
}

TEST(hooks_allocator_node, id_constructor_order)
{
    node::id_t id(9, 5);
    EXPECT_EQ(id.signature, 9u);
    EXPECT_EQ(id.index,     5u);
}



//=======================
//----ALLOCATOR
//=======================
TEST(hooks_allocator, empty_and_full)
{
    hooks_allocator h;
    h.reserve(2);
    EXPECT_TRUE (h.empty());
    EXPECT_FALSE(h.full());
    h.allocate();
    EXPECT_FALSE(h.empty());
    EXPECT_FALSE(h.full());
    h.allocate();
    EXPECT_FALSE(h.empty());
    EXPECT_TRUE (h.full());
}

TEST(hooks_allocator, remove_then_destroy)
{
    hooks_allocator h;
    h.reserve(3);
    h.allocate();
    h.allocate();
    h.remove();
    EXPECT_EQ(h.size(),     0u);
    EXPECT_EQ(h.capacity(), 0u);
    //the destructor runs remove() again: it must be a no-op
}

TEST(hooks_allocator, destroy_with_no_nodes)
{
    hooks_allocator h;
    h.reserve(2);
}

TEST(hooks_allocator, reserve_twice_restarts)
{
    hooks_allocator h;
    h.reserve(4);
    h.allocate();
    h.reserve(8);
    EXPECT_EQ(h.size(),     0u);
    EXPECT_EQ(h.capacity(), 8u);
}

TEST(hooks_allocator, find_and_get_node)
{
    hooks_allocator h;
    h.reserve(2);
    node *_a = h.allocate();
    node *_b = h.allocate();
    _b->reserve(node::id_t(7, 1), 2, sizeof(int));

    EXPECT_EQ(h.get_node(0), _a);
    EXPECT_EQ(h.find_node(7), _b);
    EXPECT_EQ(h.find_node(99), nullptr);
}

TEST(hooks_allocator_death, allocate_when_full)
{
    hooks_allocator h;
    h.reserve(1);
    h.allocate();
    EXPECT_DEATH(h.allocate(), "MEMORY ERROR");
}

//only allocated nodes can be read: an index past them is out of bounds
TEST(hooks_allocator_death, get_node_out_of_bounds)
{
    hooks_allocator h;
    h.reserve(3);
    h.allocate();
    EXPECT_EQ(h.get_node(0)->get_id().index, 0u);
    EXPECT_DEATH(h.get_node(1),  "MEMORY ERROR");   //reserved but never allocated
    EXPECT_DEATH(h.get_node(99), "MEMORY ERROR");
}

TEST(hooks_allocator_death, reserve_rejects_size_overflow)
{
    hooks_allocator h;
    EXPECT_DEATH(h.reserve(SIZE_MAX / 8), "MEMORY ERROR");   //sizeof(node) * n would wrap
}



//=======================
//----NODE
//=======================
TEST(hooks_allocator_node, reserve_and_allocate)
{
    hooks_allocator h;
    h.reserve(1);
    node *_n = h.allocate();
    _n->reserve(node::id_t(1, 0), 2, sizeof(int));
    *static_cast<int*>(_n->allocate()) = 10;
    *static_cast<int*>(_n->allocate()) = 20;
    EXPECT_TRUE(_n->full());
    EXPECT_EQ(*static_cast<int*>(_n->data(1)), 20);
}

TEST(hooks_allocator_node, remove_resets_pointer)
{
    hooks_allocator h;
    h.reserve(1);
    node *_n = h.allocate();
    _n->reserve(node::id_t(1, 0), 4, sizeof(int));
    _n->allocate();
    _n->remove();
    EXPECT_EQ(_n->data(), nullptr);
    EXPECT_EQ(_n->capacity(), 0u);
    //the node destructor runs remove() again: it must be a no-op
}

TEST(hooks_allocator_node, reserve_twice_resets_counters)
{
    hooks_allocator h;
    h.reserve(1);
    node *_n = h.allocate();
    _n->reserve(node::id_t(7, 3), 4, sizeof(int));
    _n->allocate();
    _n->allocate();
    _n->reserve(node::id_t(9, 5), 8, sizeof(int));
    EXPECT_EQ(_n->size(),     0u);
    EXPECT_EQ(_n->capacity(), 8u);
    EXPECT_EQ(_n->get_id().signature, 9u);
    EXPECT_EQ(_n->get_id().index,     5u);
}

TEST(hooks_allocator_node, reserve_with_own_id)
{
    hooks_allocator h;
    h.reserve(1);
    node *_n = h.allocate();
    _n->reserve(node::id_t(9, 5), 8, sizeof(int));
    _n->reserve(_n->get_id(), 2, sizeof(int));
    EXPECT_EQ(_n->get_id().signature, 9u);
    EXPECT_EQ(_n->get_id().index,     5u);
    EXPECT_EQ(_n->capacity(), 2u);
}

//allocate(signature) sets the id; reserve(n, sizeof) changes only the memory
TEST(hooks_allocator_node, allocate_with_signature_then_reserve_memory)
{
    hooks_allocator h;
    h.reserve(2);
    h.allocate(10);
    node *_n = h.allocate(20);
    EXPECT_EQ(_n->get_id().signature, 20u);
    EXPECT_EQ(_n->get_id().index,     1u);
    EXPECT_EQ(h.find_node(20), _n);

    _n->reserve(4, sizeof(int));
    _n->allocate();
    _n->reserve(8, sizeof(int));        //second time: memory replaced, id kept
    EXPECT_EQ(_n->get_id().signature, 20u);
    EXPECT_EQ(_n->get_id().index,     1u);
    EXPECT_EQ(_n->capacity(), 8u);
    EXPECT_EQ(_n->size(),     0u);
}

TEST(hooks_allocator_node, expand_preserves_data)
{
    hooks_allocator h;
    h.reserve(1);
    node *_n = h.allocate();
    _n->reserve(node::id_t(1, 0), 2, sizeof(int));
    *static_cast<int*>(_n->allocate()) = 42;
    _n->expand(6);
    EXPECT_EQ(_n->capacity(), 8u);
    EXPECT_EQ(_n->size(),     1u);
    EXPECT_EQ(*static_cast<int*>(_n->data()), 42);
}

TEST(hooks_allocator_node_death, expand_without_reserve)
{
    hooks_allocator h;
    h.reserve(1);
    node *_n = h.allocate();
    EXPECT_DEATH(_n->expand(8), "MEMORY ERROR");
}

TEST(hooks_allocator_node_death, reserve_rejects_size_overflow)
{
    hooks_allocator h;
    h.reserve(1);
    node *_n = h.allocate();
    EXPECT_DEATH(_n->reserve(node::id_t(1, 0), SIZE_MAX / 2, 4), "MEMORY ERROR");
}

TEST(hooks_allocator_node_death, set_allocations_within_capacity)
{
    hooks_allocator h;
    h.reserve(1);
    node *_n = h.allocate();
    _n->reserve(node::id_t(1, 0), 2, sizeof(int));
    _n->set_allocations(2);
    EXPECT_EQ(_n->size(), 2u);
    EXPECT_DEATH(_n->set_allocations(3), "MEMORY ERROR");
}

TEST(hooks_allocator_node_death, expand_rejects_size_overflow)
{
    hooks_allocator h;
    h.reserve(1);
    node *_n = h.allocate();
    _n->reserve(node::id_t(1, 0), 2, sizeof(int));
    EXPECT_DEATH(_n->expand(SIZE_MAX),     "MEMORY ERROR");   //capacity + n would wrap
    EXPECT_DEATH(_n->expand(SIZE_MAX / 4), "MEMORY ERROR");   //(capacity + n) * sizeof would wrap
}



//=======================
//----ECS ALLOCATOR
//=======================
TEST(ecs_allocator, members)
{
    edera::ecs_allocator e;
    e.table_allocator.reserve(1);
    e.data_allocator .reserve(2);
    e.list_allocator .reserve(3);
    EXPECT_EQ(e.table_allocator.capacity(), 1u);
    EXPECT_EQ(e.data_allocator .capacity(), 2u);
    EXPECT_EQ(e.list_allocator .capacity(), 3u);
}
