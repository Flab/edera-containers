//
// edera - tests for edera/ecs: entity, entity_table, component, ecs_manager
//

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "edera/ecs/ecs.h"

using edera::ecs::entity;
using edera::ecs::entity_table;
using edera::ecs::component;
using edera::ecs::ecs_manager;

namespace{
    struct position{ float x, y; };
    struct velocity{ float x, y; };
    struct big{ double a[4]; };
}//{}



//=====================================================================================
//----ENTITY
//=====================================================================================
TEST(entity, default_is_empty)
{
    entity e;
    EXPECT_TRUE(e.empty());
    EXPECT_EQ(e.hash_id, 0u);
    EXPECT_EQ(e, entity{});
    EXPECT_NE(e, entity{7});
}



//=====================================================================================
//----ENTITY TABLE
//=====================================================================================
TEST(entity_table, create_find_remove)
{
    entity_table t;
    t.reserve(8);
    entity a = t.create("alpha");
    entity b = t.create("beta");
    ASSERT_FALSE(a.empty());
    ASSERT_FALSE(b.empty());
    EXPECT_NE(a, b);
    EXPECT_EQ(t.size(), 2u);
    EXPECT_STREQ(t.find_name(a)->c_str(), "alpha");
    EXPECT_STREQ(t.find_name(b)->c_str(), "beta");

    EXPECT_TRUE(t.remove(a));
    EXPECT_FALSE(t.remove(a));
    EXPECT_FALSE(t.contains(a));
    EXPECT_EQ(t.find_name(a), nullptr);
    EXPECT_TRUE(t.contains(b));
    EXPECT_EQ(t.size(), 1u);
}

TEST(entity_table, duplicate_name_gives_empty_entity)
{
    entity_table t;
    t.reserve(4);
    entity a = t.create("same");
    entity b = t.create("same");
    EXPECT_FALSE(a.empty());
    EXPECT_TRUE(b.empty());
    EXPECT_EQ(t.size(), 1u);
}

TEST(entity_table, empty_entity_is_never_found)
{
    entity_table t;
    t.reserve(4);
    t.create("x");
    EXPECT_EQ(t.find_name(entity{}), nullptr);
    EXPECT_FALSE(t.remove(entity{}));
}

TEST(entity_table, expand_keeps_entities)
{
    entity_table t;
    t.reserve(4);
    std::vector<entity> es;
    for(int i = 0; i < 4; ++i)
        es.push_back(t.create(("e" + std::to_string(i)).c_str()));
    const size_t old_capacity = t.capacity();
    t.expand(100);
    EXPECT_GT(t.capacity(), old_capacity);
    for(int i = 0; i < 4; ++i)
        EXPECT_EQ(std::string(t.find_name(es[i])->c_str()), "e" + std::to_string(i));
}

TEST(entity_table_death, create_in_full_table_aborts)
{
    entity_table t;
    t.reserve(1);
    size_t i = 0;
    while(!t.full())
        t.create(("e" + std::to_string(i++)).c_str());
    EXPECT_DEATH(t.create("one_more"), "");
}



//=====================================================================================
//----ECS MANAGER: ENTITIES
//=====================================================================================
TEST(ecs_manager, entities)
{
    ecs_manager m;
    m.reserve_entities(8);
    entity p = m.create_entity("player");
    entity e = m.create_entity("enemy");
    EXPECT_EQ(m.numof_entities(), 2u);
    EXPECT_STREQ(m.entity_name(p)->c_str(), "player");
    EXPECT_TRUE(m.create_entity("player").empty());

    EXPECT_TRUE(m.destroy_entity(p));
    EXPECT_FALSE(m.contains_entity(p));
    EXPECT_EQ(m.entity_name(p), nullptr);
    EXPECT_TRUE(m.contains_entity(e));
    EXPECT_EQ(m.numof_entities(), 1u);
}

TEST(ecs_manager, create_entity_never_grows_by_itself)
{
    ecs_manager m;
    m.reserve_entities(4);
    const size_t n = [&]{ size_t i = 0; while(!m.entities_full()) m.create_entity(("e" + std::to_string(i++)).c_str()); return i; }();
    m.expand_entities(4);
    EXPECT_FALSE(m.entities_full());
    EXPECT_FALSE(m.create_entity("after_expand").empty());
    EXPECT_EQ(m.numof_entities(), n + 1);
}

TEST(ecs_manager, instance_is_one_object)
{
    EXPECT_EQ(&ecs_manager::instance(), &ecs_manager::instance());
}



//=====================================================================================
//----ECS MANAGER: COMPONENTS
//=====================================================================================
TEST(ecs_manager, register_and_get_by_index_and_signature_share_data)
{
    ecs_manager m;
    m.reserve_entities(8);
    entity p = m.create_entity("player");

    const size_t ipos = m.register_component<position>(8, "position");
    const size_t ivel = m.register_component<velocity>(8, "velocity");
    EXPECT_EQ(ipos, 0u);
    EXPECT_EQ(ivel, 1u);
    EXPECT_EQ(m.numof_components(), 2u);

    component<position> a = m.get_component<position>(ipos);
    component<position> b = m.get_component<position>("position");
    ASSERT_TRUE(a.valid());
    ASSERT_TRUE(b.valid());
    ASSERT_NE(a.push(position{1, 2}, p), nullptr);
    ASSERT_NE(b.find(p), nullptr);
    EXPECT_EQ(b.find(p)->x, 1.f);
    EXPECT_EQ(b.size(), 1u);

    component<velocity> v = m.get_component<velocity>("velocity");
    EXPECT_EQ(v.size(), 0u);
    EXPECT_FALSE(v.contains(p));
}

TEST(ecs_manager, unknown_signature_gives_null_handle)
{
    ecs_manager m;
    m.register_component<position>(4, "position");
    EXPECT_FALSE(m.get_component<position>("nothing").valid());
}

TEST(ecs_manager_death, same_signature_twice_aborts)
{
    ecs_manager m;
    m.register_component<position>(4, "position");
    EXPECT_DEATH(m.register_component<position>(4, "position"), "");
}

TEST(ecs_manager_death, get_with_other_type_size_aborts)
{
    ecs_manager m;
    const size_t i = m.register_component<position>(4, "position");
    EXPECT_DEATH(m.get_component<big>(i), "");
    EXPECT_DEATH(m.get_component<big>("position"), "");
}

TEST(ecs_manager_death, too_many_components_aborts)
{
    ecs_manager m;
    for(size_t i = 0; i < ecs_manager::k_max_components; ++i)
        m.register_component<position>(1, ("c" + std::to_string(i)).c_str());
    EXPECT_DEATH(m.register_component<position>(1, "one_more"), "");
}



//=====================================================================================
//----COMPONENT
//=====================================================================================
namespace{
    struct fixture{
        ecs_manager m;
        std::vector<entity> es;
        fixture(size_t numof_entities, size_t numof_elements){
            m.reserve_entities(numof_entities);
            for(size_t i = 0; i < numof_entities; ++i)
                es.push_back(m.create_entity(("e" + std::to_string(i)).c_str()));
            m.register_component<position>(numof_elements, "position");
        }
        component<position> pos(){ return m.get_component<position>("position"); }
    };
}//{}

TEST(component, push_twice_keeps_old_value)
{
    fixture f{2, 4};
    auto c = f.pos();
    ASSERT_NE(c.push(position{1, 1}, f.es[0]), nullptr);
    EXPECT_EQ(c.push(position{9, 9}, f.es[0]), nullptr);
    EXPECT_EQ(c.size(), 1u);
    EXPECT_EQ(c.find(f.es[0])->x, 1.f);
}

TEST(component, pop_middle_moves_last_and_keeps_lookup)
{
    fixture f{3, 4};
    auto c = f.pos();
    c.push(position{0, 0}, f.es[0]);
    c.push(position{1, 1}, f.es[1]);
    c.push(position{2, 2}, f.es[2]);

    EXPECT_TRUE(c.pop(f.es[0]));   //es[2] moves into slot 0
    EXPECT_EQ(c.size(), 2u);
    EXPECT_FALSE(c.contains(f.es[0]));
    ASSERT_NE(c.find(f.es[2]), nullptr);
    EXPECT_EQ(c.find(f.es[2])->x, 2.f);
    EXPECT_EQ(c.entity_at(0), f.es[2]);
    EXPECT_EQ(c[0].x, 2.f);

    //the moved entity can be popped and its data is the right one
    EXPECT_TRUE(c.pop(f.es[2]));
    EXPECT_EQ(c.size(), 1u);
    EXPECT_EQ(c.find(f.es[1])->x, 1.f);
}

TEST(component, pop_missing_or_empty_entity_is_false)
{
    fixture f{2, 4};
    auto c = f.pos();
    c.push(position{1, 1}, f.es[0]);
    EXPECT_FALSE(c.pop(f.es[1]));
    EXPECT_FALSE(c.pop(entity{}));
    EXPECT_TRUE(c.pop(f.es[0]));
    EXPECT_FALSE(c.pop(f.es[0]));
    EXPECT_TRUE(c.empty());
}

TEST(component, expand_keeps_data)
{
    fixture f{8, 2};
    auto c = f.pos();
    c.push(position{0, 0}, f.es[0]);
    c.push(position{1, 1}, f.es[1]);
    EXPECT_TRUE(c.full());
    c.expand(6);
    EXPECT_EQ(c.capacity(), 8u);
    for(size_t i = 2; i < 8; ++i)
        ASSERT_NE(c.push(position{float(i), 0}, f.es[i]), nullptr);
    for(size_t i = 0; i < 8; ++i)
        EXPECT_EQ(c.find(f.es[i])->x, float(i));
}

TEST(component, iterate_array)
{
    fixture f{4, 4};
    auto c = f.pos();
    for(size_t i = 0; i < 4; ++i)
        c.push(position{float(i), 1}, f.es[i]);
    float sum = 0;
    for(const position &p : c.get_array())
        sum += p.x;
    EXPECT_EQ(sum, 6.f);
    float sum2 = 0;
    for(const position &p : c)
        sum2 += p.x;
    EXPECT_EQ(sum2, 6.f);
}

//random push/pop against std::unordered_map: find, entity_at and size stay consistent
TEST(component, random_ops_match_reference)
{
    const size_t n = 64;
    fixture f{n, n};
    auto c = f.pos();
    std::unordered_map<uint32_t, float> ref;
    std::mt19937 rng{12345};
    for(int step = 0; step < 5000; ++step){
        const entity e = f.es[rng() % n];
        if(rng() % 2){
            const float x = float(step);
            const bool added = c.push(position{x, 0}, e) != nullptr;
            EXPECT_EQ(added, ref.emplace(e.hash_id, x).second);
        }else{
            EXPECT_EQ(c.pop(e), ref.erase(e.hash_id) == 1);
        }
        ASSERT_EQ(c.size(), ref.size());
    }
    for(size_t i = 0; i < c.size(); ++i){
        const entity e = c.entity_at(i);
        ASSERT_EQ(ref.count(e.hash_id), 1u);
        EXPECT_EQ(c[i].x, ref[e.hash_id]);
        EXPECT_EQ(c.find(e), &c[i]);
    }
}

TEST(component_death, push_into_full_component_aborts)
{
    fixture f{2, 1};
    auto c = f.pos();
    c.push(position{0, 0}, f.es[0]);
    EXPECT_DEATH(c.push(position{1, 1}, f.es[1]), "");
}

TEST(component_death, push_empty_entity_aborts)
{
    fixture f{1, 1};
    auto c = f.pos();
    EXPECT_DEATH(c.push(position{1, 1}, entity{}), "");
}



//=====================================================================================
//----THREADS: changes lock by themselves, readers hold shared_access()
//=====================================================================================
TEST(ecs_threads, changes_and_readers_on_one_manager)
{
    const size_t per_thread = 200;
    const size_t numof_threads = 4;
    ecs_manager m;
    m.reserve_entities(numof_threads * per_thread);
    m.register_component<position>(numof_threads * per_thread, "position");

    std::atomic<bool> done{false};
    auto writer = [&](size_t t){
        auto c = m.get_component<position>("position");
        m.register_component<velocity>(1, ("velocity" + std::to_string(t)).c_str());
        for(size_t i = 0; i < per_thread; ++i){
            const std::string name = "t" + std::to_string(t) + "_" + std::to_string(i);
            const entity e = m.create_entity(name.c_str());
            c.push(position{1, 0}, e);
            if(i % 4 == 0){
                c.pop(e);
                m.destroy_entity(e);
            }
        }
    };
    auto reader = [&]{
        while(!done){
            auto guard = m.shared_access();
            auto c = m.get_component<position>("position");
            float sum = 0;
            for(const position &p : c.get_array())
                sum += p.x;
            EXPECT_EQ(sum, float(c.size()));
            for(size_t i = 0; i < c.size(); ++i){
                const entity e = c.entity_at(i);
                EXPECT_EQ(c.find(e), &c[i]);
                EXPECT_NE(m.entity_name(e), nullptr);
            }
            for(size_t i = 1; i < m.numof_components(); ++i)
                EXPECT_TRUE(m.get_component<velocity>(i).valid());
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

    EXPECT_EQ(m.numof_entities(), numof_threads * per_thread * 3 / 4);
    EXPECT_EQ(m.get_component<position>("position").size(), numof_threads * per_thread * 3 / 4);
    EXPECT_EQ(m.numof_components(), 1 + numof_threads);
}

namespace{
    //true if change() waited until the shared_access() guard was released
    template <typename CHANGE>
    bool waits_for_shared_access(ecs_manager &m, CHANGE change){
        std::atomic<bool> changed{false};
        std::thread t;
        bool waited = false;
        {
            auto guard = m.shared_access();
            t = std::thread{[&]{ change(); changed = true; }};
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            waited = !changed;
        }
        t.join();
        return waited && changed;
    }
}//{}

TEST(ecs_threads, component_expand_waits_for_shared_access)
{
    ecs_manager m;
    m.register_component<position>(4, "position");
    auto c = m.get_component<position>("position");
    EXPECT_TRUE(waits_for_shared_access(m, [&]{ c.expand(100); }));
    EXPECT_EQ(c.capacity(), 104u);
}

TEST(ecs_threads, reserve_entities_waits_for_shared_access)
{
    ecs_manager m;
    EXPECT_TRUE(waits_for_shared_access(m, [&]{ m.reserve_entities(8); }));
    EXPECT_FALSE(m.create_entity("a").empty());
}

TEST(ecs_threads, expand_entities_waits_for_shared_access)
{
    ecs_manager m;
    m.reserve_entities(1);
    EXPECT_TRUE(waits_for_shared_access(m, [&]{ m.expand_entities(8); }));
    EXPECT_FALSE(m.entities_full());
}
