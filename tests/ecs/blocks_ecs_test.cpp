//
// edera - tests for edera/ecs/blocks_ecs.h: layout, block_component, blocks_ecs
//

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "edera/ecs/blocks_ecs.h"

using edera::ecs::entity;
using edera::ecs::blocks_ecs;

namespace{
    struct position{ float x, y; };
    struct velocity{ float x, y; };
    struct alignas(64) simd{ float v[16]; };

    //counts live objects: every built object is destroyed exactly once
    struct tracked{
        static int live;
        int value;
        explicit tracked(int v) : value{v} { ++live; }
        tracked(const tracked &o) : value{o.value} { ++live; }
        tracked(tracked &&o) noexcept : value{o.value} { ++live; }
        tracked& operator =(const tracked &) = default;
        tracked& operator =(tracked &&) = default;
        ~tracked(){ --live; }
    };
    int tracked::live = 0;

    struct thrower{
        explicit thrower(bool fail){ if(fail) throw 1; }
    };

    using game_ecs = blocks_ecs<position, velocity>;

    game_ecs::layout small_layout(size_t numof_entities, size_t numof_position, size_t numof_velocity){
        game_ecs::layout l;
        l.set_entities(numof_entities)
         .set_component<position>(numof_position)
         .set_component<velocity>(numof_velocity);
        return l;
    }

    std::vector<entity> make_entities(game_ecs &ecs, size_t n){
        std::vector<entity> es;
        for(size_t i = 0; i < n; ++i)
            es.push_back(ecs.create_entity(("e" + std::to_string(i)).c_str()));
        return es;
    }
}//{}

template<> struct edera::is_trivially_relocatable<tracked> : std::true_type {};
template<> struct edera::is_trivially_relocatable<thrower> : std::true_type {};



//=====================================================================================
//----LAYOUT
//=====================================================================================
TEST(blocks_ecs_layout, keeps_the_numbers)
{
    game_ecs::layout l = small_layout(10, 7, 3);
    EXPECT_EQ(l.entities(), 10u);
    EXPECT_EQ(l.component<position>(), 7u);
    EXPECT_EQ(l.component<velocity>(), 3u);
}

TEST(blocks_ecs_layout, one_block_of_the_layout_size)
{
    game_ecs::layout l = small_layout(100, 100, 50);
    game_ecs ecs{l};
    EXPECT_EQ(ecs.memory_size(), l.calculate_size());
    EXPECT_EQ(ecs.max_entities(), 100u);
    EXPECT_EQ(ecs.get<position>().capacity(), 100u);
    EXPECT_EQ(ecs.get<velocity>().capacity(), 50u);
}

//the size is enough also for odd counts and over-aligned types (allocate_block aborts otherwise)
TEST(blocks_ecs_layout, size_is_enough_for_any_count_and_alignment)
{
    using odd_ecs = blocks_ecs<char, simd, position, double>;
    for(size_t n : {1u, 3u, 7u, 15u, 16u, 17u, 100u, 1001u}){
        odd_ecs::layout l;
        l.set_entities(n).set_component<char>(n).set_component<simd>(n + 1)
         .set_component<position>(n + 2).set_component<double>(n + 3);
        odd_ecs ecs{l};
        EXPECT_EQ(ecs.get<simd>().capacity(), n + 1);
        const entity e = ecs.create_entity("a");
        simd *s = ecs.get<simd>().push(simd{}, e);
        EXPECT_EQ(reinterpret_cast<uintptr_t>(s) % 64, 0u);
    }
}

TEST(blocks_ecs_death, forgotten_component_aborts)
{
    game_ecs::layout l;
    l.set_entities(4).set_component<position>(4);
    EXPECT_DEATH(game_ecs{l}, "");
}

TEST(blocks_ecs_death, zero_entities_aborts)
{
    game_ecs::layout l = small_layout(0, 1, 1);
    EXPECT_DEATH(game_ecs{l}, "");
}



//=====================================================================================
//----ENTITIES
//=====================================================================================
TEST(blocks_ecs, entities)
{
    game_ecs ecs{small_layout(4, 1, 1)};
    entity p = ecs.create_entity("player");
    entity e = ecs.create_entity("enemy");
    EXPECT_EQ(ecs.numof_entities(), 2u);
    EXPECT_STREQ(ecs.entity_name(p)->c_str(), "player");
    EXPECT_TRUE(ecs.create_entity("player").empty());
    EXPECT_EQ(ecs.numof_entities(), 2u);

    EXPECT_TRUE(ecs.destroy_entity(p));
    EXPECT_FALSE(ecs.destroy_entity(p));
    EXPECT_FALSE(ecs.contains_entity(p));
    EXPECT_EQ(ecs.entity_name(p), nullptr);
    EXPECT_TRUE(ecs.contains_entity(e));
    EXPECT_EQ(ecs.entity_name(entity{}), nullptr);
}

//position is an aggregate: emplace builds it with braces
TEST(blocks_ecs, emplace_builds_an_aggregate)
{
    game_ecs ecs{small_layout(4, 2, 1)};
    entity e = ecs.create_entity("player");

    position *p = ecs.get<position>().emplace(e, 1.0f, 2.0f);
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->y, 2.0f);
    EXPECT_EQ(ecs.get<position>().find(e), p);
}

TEST(blocks_ecs, entities_up_to_the_layout_number)
{
    game_ecs ecs{small_layout(3, 1, 1)};
    auto es = make_entities(ecs, 3);
    EXPECT_TRUE(ecs.entities_full());
    EXPECT_DEATH(ecs.create_entity("one_more"), "");

    //a destroyed entity frees its place
    EXPECT_TRUE(ecs.destroy_entity(es[0]));
    EXPECT_FALSE(ecs.entities_full());
    EXPECT_FALSE(ecs.create_entity("new").empty());
}



//=====================================================================================
//----COMPONENTS
//=====================================================================================
TEST(blocks_ecs, components_are_separate)
{
    game_ecs ecs{small_layout(4, 4, 4)};
    auto es = make_entities(ecs, 2);
    ASSERT_NE(ecs.get<position>().push(position{1, 2}, es[0]), nullptr);
    ASSERT_NE(ecs.get<velocity>().push(velocity{3, 4}, es[1]), nullptr);
    EXPECT_EQ(ecs.get<position>().find(es[0])->y, 2.f);
    EXPECT_EQ(ecs.get<position>().find(es[1]), nullptr);
    EXPECT_EQ(ecs.get<velocity>().find(es[1])->x, 3.f);
    EXPECT_FALSE(ecs.get<velocity>().contains(es[0]));
}

TEST(blocks_ecs, push_twice_keeps_old_value)
{
    game_ecs ecs{small_layout(2, 4, 1)};
    auto es = make_entities(ecs, 1);
    auto &pos = ecs.get<position>();
    ASSERT_NE(pos.push(position{1, 1}, es[0]), nullptr);
    EXPECT_EQ(pos.push(position{9, 9}, es[0]), nullptr);
    EXPECT_EQ(pos.size(), 1u);
    EXPECT_EQ(pos.find(es[0])->x, 1.f);
}

TEST(blocks_ecs, pop_middle_moves_last_and_keeps_lookup)
{
    game_ecs ecs{small_layout(3, 3, 1)};
    auto es = make_entities(ecs, 3);
    auto &pos = ecs.get<position>();
    for(size_t i = 0; i < 3; ++i)
        pos.push(position{float(i), 0}, es[i]);

    EXPECT_TRUE(pos.pop(es[0]));   //es[2] moves into slot 0
    EXPECT_FALSE(pos.contains(es[0]));
    EXPECT_EQ(pos.entity_at(0), es[2]);
    EXPECT_EQ(pos.find(es[2]), &pos[0]);
    EXPECT_EQ(pos[0].x, 2.f);

    EXPECT_TRUE(pos.pop(es[2]));
    EXPECT_EQ(pos.size(), 1u);
    EXPECT_EQ(pos.find(es[1])->x, 1.f);
    EXPECT_FALSE(pos.pop(es[2]));
    EXPECT_FALSE(pos.pop(entity{}));
}

TEST(blocks_ecs, iterate_with_range_for)
{
    game_ecs ecs{small_layout(4, 4, 1)};
    auto es = make_entities(ecs, 4);
    for(size_t i = 0; i < 4; ++i)
        ecs.get<position>().push(position{float(i), 1}, es[i]);
    float sum = 0;
    for(position &p : ecs.get<position>())
        sum += p.x;
    EXPECT_EQ(sum, 6.f);
}

TEST(blocks_ecs, random_ops_match_reference)
{
    const size_t n = 64;
    game_ecs ecs{small_layout(n, n, 1)};
    auto es = make_entities(ecs, n);
    auto &pos = ecs.get<position>();
    std::unordered_map<uint32_t, float> ref;
    std::mt19937 rng{12345};
    for(int step = 0; step < 5000; ++step){
        const entity e = es[rng() % n];
        if(rng() % 2){
            const float x = float(step);
            EXPECT_EQ(pos.push(position{x, 0}, e) != nullptr, ref.emplace(e.hash_id, x).second);
        }else{
            EXPECT_EQ(pos.pop(e), ref.erase(e.hash_id) == 1);
        }
        ASSERT_EQ(pos.size(), ref.size());
    }
    for(size_t i = 0; i < pos.size(); ++i){
        const entity e = pos.entity_at(i);
        ASSERT_EQ(ref.count(e.hash_id), 1u);
        EXPECT_EQ(pos[i].x, ref[e.hash_id]);
        EXPECT_EQ(pos.find(e), &pos[i]);
    }
}

TEST(blocks_ecs, destructors_run_in_pop_and_at_the_end)
{
    tracked::live = 0;
    {
        using t_ecs = blocks_ecs<tracked>;
        t_ecs::layout l;
        l.set_entities(3).set_component<tracked>(3);
        t_ecs ecs{l};
        entity a = ecs.create_entity("a"), b = ecs.create_entity("b"), c = ecs.create_entity("c");
        auto &t = ecs.get<tracked>();
        t.emplace(a, 1);
        t.emplace(b, 2);
        t.push(tracked{3}, c);
        EXPECT_EQ(tracked::live, 3);
        t.pop(a);
        EXPECT_EQ(tracked::live, 2);
        EXPECT_EQ(t.find(c)->value, 3);
    }
    EXPECT_EQ(tracked::live, 0);
}

TEST(blocks_ecs, throwing_constructor_leaves_component_unchanged)
{
    using t_ecs = blocks_ecs<thrower>;
    t_ecs::layout l;
    l.set_entities(2).set_component<thrower>(2);
    t_ecs ecs{l};
    entity a = ecs.create_entity("a");
    auto &t = ecs.get<thrower>();
    EXPECT_THROW(t.emplace(a, true), int);
    EXPECT_EQ(t.size(), 0u);
    EXPECT_FALSE(t.contains(a));
    EXPECT_NE(t.emplace(a, false), nullptr);
    EXPECT_EQ(t.size(), 1u);
}

TEST(blocks_ecs_death, push_into_full_component_aborts)
{
    game_ecs ecs{small_layout(2, 1, 1)};
    auto es = make_entities(ecs, 2);
    ecs.get<position>().push(position{0, 0}, es[0]);
    EXPECT_TRUE(ecs.get<position>().full());
    EXPECT_DEATH(ecs.get<position>().push(position{1, 1}, es[1]), "");
}

TEST(blocks_ecs_death, push_empty_entity_aborts)
{
    game_ecs ecs{small_layout(1, 1, 1)};
    EXPECT_DEATH(ecs.get<position>().push(position{1, 1}, entity{}), "");
}



//=====================================================================================
//----THREADS: changes lock by themselves, readers hold shared_access()
//=====================================================================================
TEST(blocks_ecs_threads, changes_and_readers_on_one_ecs)
{
    const size_t per_thread = 200;
    const size_t numof_threads = 4;
    const size_t total = numof_threads * per_thread;
    game_ecs ecs{small_layout(total, total, 1)};

    std::atomic<bool> done{false};
    auto writer = [&](size_t t){
        auto &pos = ecs.get<position>();
        for(size_t i = 0; i < per_thread; ++i){
            const std::string name = "t" + std::to_string(t) + "_" + std::to_string(i);
            const entity e = ecs.create_entity(name.c_str());
            pos.push(position{1, 0}, e);
            if(i % 4 == 0){
                pos.pop(e);
                ecs.destroy_entity(e);
            }
        }
    };
    auto reader = [&]{
        while(!done){
            auto guard = ecs.shared_access();
            const auto &pos = ecs.get<position>();
            float sum = 0;
            for(const position &p : pos)
                sum += p.x;
            EXPECT_EQ(sum, float(pos.size()));
            for(size_t i = 0; i < pos.size(); ++i){
                const entity e = pos.entity_at(i);
                EXPECT_EQ(pos.find(e), &pos[i]);
                EXPECT_NE(ecs.entity_name(e), nullptr);
            }
        }
    };
    std::thread r1{reader}, r2{reader};
    std::vector<std::thread> ws;
    for(size_t t = 0; t < numof_threads; ++t)
        ws.emplace_back(writer, t);
    for(auto &w : ws)
        w.join();
    done = true;
    r1.join();
    r2.join();

    EXPECT_EQ(ecs.numof_entities(), total * 3 / 4);
    EXPECT_EQ(ecs.get<position>().size(), total * 3 / 4);
}

TEST(blocks_ecs_threads, push_waits_for_shared_access)
{
    game_ecs ecs{small_layout(2, 2, 1)};
    const entity e = ecs.create_entity("a");
    std::atomic<bool> pushed{false};
    std::thread t;
    {
        auto guard = ecs.shared_access();
        t = std::thread{[&]{ ecs.get<position>().push(position{1, 1}, e); pushed = true; }};
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        EXPECT_FALSE(pushed);   //waits while the guard lives
    }
    t.join();
    EXPECT_TRUE(pushed);
}
