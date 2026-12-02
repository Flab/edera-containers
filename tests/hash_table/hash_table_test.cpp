//
// edera - hash tables: dhstable, xhstable, sub_hstable, hooks_hstable
//

#include <gtest/gtest.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "edera/hash_table/dyn_hstable.h"
#include "edera/hash_table/fix_hstable.h"
#include "edera/hash_table/sub_hstable.h"
#include "edera/hash_table/hooks_hstable.h"

using edera::dhstable;
using edera::xhstable;
using edera::sub_hstable;
using edera::hooks_hstable;
using edera::blocks_allocator;
using edera::hooks_allocator;
using edera::hash_utils;


//=======================
//----TEST TYPES
//=======================
namespace {
    //counts live objects: a leak or a double destruction shows up in count
    struct live
    {
        static int count;
        int v;
        live(int value) : v{value}            { ++count; }
        live(const live &o) : v{o.v}          { ++count; }
        live(live &&o)noexcept : v{o.v}       { ++count; }
        live& operator =(const live &) = default;
        ~live()                               { --count; }
    };
    int live::count = 0;

    //no default constructor: the slots are raw memory
    struct no_default
    {
        int a, b;
        no_default(int x, int y) : a{x}, b{y} {}
    };

    //the constructor throws for a negative value
    struct thrower
    {
        int v;
        thrower(int value) : v{value} { if(value < 0) throw 1; }   //int: std::runtime_error trips ASan with libc++
    };
}//{}

//value of key, -1 if missing: a lost key fails the test instead of crashing it
template <typename TABLE, typename KEY>
static int value_of(const TABLE &t, KEY key){
    const auto *_p = t.find(key);
    return _p ? _p->v : -1;
}

//moved by memcpy in sub_hstable: fine for these types (no self pointers)
template<> struct edera::is_trivially_relocatable<live>    : std::true_type {};
template<> struct edera::is_trivially_relocatable<thrower> : std::true_type {};



//=====================================================================================
//----ENVIRONMENTS: every table with capacity 16 (room for 14), same tests for all of them
//=====================================================================================
namespace {
    constexpr size_t k_capacity = 16;   //slots
    constexpr size_t k_room     = 14;   //elements asked: 16 * 7/8

    struct dyn_family{
        template <typename T> struct env{
            dhstable<T> t;
            env(){ t.reserve(k_room); }
        };
    };

    struct fix_family{
        template <typename T> struct env{
            xhstable<T, k_room> t;
        };
    };

    struct sub_family{
        template <typename T> struct env{
            blocks_allocator      a;   //declared first: outlives the table
            sub_hstable<T>        t;
            env(){
                a.reserve(blocks_allocator::aligned_size(sub_hstable<T>::calculate_table_size(k_room)));
                t.reserve(a, k_room);
            }
        };
    };

    struct hooks_family{
        template <typename T> struct env{
            hooks_allocator  a;
            hooks_hstable<T> t;
            env(){
                a.reserve(4);
                t.reserve(a, k_room, 1);
            }
            ~env(){ t.clear(); }   //handle: the elements are destroyed only by clear()
        };
    };
}//{}

template <typename F>
class hstable : public ::testing::Test {};

template <typename F>
class hstableDeathTest : public ::testing::Test {};

using families = ::testing::Types<dyn_family, fix_family, sub_family, hooks_family>;
TYPED_TEST_SUITE(hstable,          families);
TYPED_TEST_SUITE(hstableDeathTest, families);

#define ENV(T) typename TypeParam::template env<T>



//=======================
//----COMMON BEHAVIOR
//=======================
TYPED_TEST(hstable, insert_find_size)
{
    live::count = 0;
    {
        ENV(live) e;
        EXPECT_EQ(e.t.capacity(), k_capacity);
        EXPECT_TRUE(e.t.empty());

        live *_p = e.t.insert(7u, live{70});
        ASSERT_NE(_p, nullptr);
        EXPECT_EQ(_p->v, 70);
        e.t.insert(8u, live{80});
        e.t.insert(100u, live{1000});

        EXPECT_EQ(e.t.size(), 3u);
        EXPECT_EQ(value_of(e.t, 7u),   70);
        EXPECT_EQ(value_of(e.t, 8u),   80);
        EXPECT_EQ(value_of(e.t, 100u), 1000);
        EXPECT_EQ(e.t.find(9u), nullptr);
        EXPECT_TRUE (e.t.contains(8u));
        EXPECT_FALSE(e.t.contains(9u));

        const auto &c = e.t;
        EXPECT_EQ(c.find(7u)->v, 70);
        EXPECT_EQ(live::count, 3);
    }
    EXPECT_EQ(live::count, 0);
}

TYPED_TEST(hstable, duplicate_key_keeps_old_value)
{
    ENV(live) e;
    e.t.insert(5u, live{1});
    EXPECT_EQ(e.t.insert(5u, live{2}), nullptr);
    EXPECT_EQ(e.t.emplace(5u, 3),      nullptr);
    EXPECT_EQ(value_of(e.t, 5u), 1);
    EXPECT_EQ(e.t.size(), 1u);
}

TYPED_TEST(hstable, string_keys)
{
    ENV(live) e;
    e.t.insert("alpha", live{1});
    e.t.insert("beta",  live{2});
    EXPECT_EQ(value_of(e.t, "alpha"), 1);
    EXPECT_EQ(value_of(e.t, hash_utils::hash_sdbm("beta")), 2);   //same key as the string
    EXPECT_TRUE (e.t.contains("beta"));
    EXPECT_FALSE(e.t.contains("gamma"));
    EXPECT_TRUE (e.t.remove("alpha"));
    EXPECT_FALSE(e.t.remove("alpha"));
    EXPECT_EQ(e.t.find("alpha"), nullptr);
}

//remove() must not cut the probe chain: the following keys stay findable
TYPED_TEST(hstable, remove_keeps_cluster_findable)
{
    ENV(live) e;
    //5, 21, 37, 53 all start at slot 5 (key & 15); 6 is pushed past them
    for(uint32_t k : {5u, 21u, 37u, 6u, 53u})
        e.t.insert(k, live{int(k)});

    EXPECT_TRUE(e.t.remove(21u));
    for(uint32_t k : {5u, 37u, 6u, 53u})
        EXPECT_EQ(value_of(e.t, k), int(k)) << k;
    EXPECT_EQ(e.t.find(21u), nullptr);

    EXPECT_TRUE(e.t.remove(5u));
    for(uint32_t k : {37u, 6u, 53u})
        EXPECT_EQ(value_of(e.t, k), int(k)) << k;
    EXPECT_EQ(e.t.size(), 3u);
}

TYPED_TEST(hstable, remove_wraps_around)
{
    ENV(live) e;
    //15, 31, 47 start at the last slot and wrap to 0, 1; 16 starts at 0 and lands on 2
    for(uint32_t k : {15u, 31u, 47u, 16u})
        e.t.insert(k, live{int(k)});

    EXPECT_TRUE(e.t.remove(15u));
    for(uint32_t k : {31u, 47u, 16u})
        EXPECT_EQ(value_of(e.t, k), int(k)) << k;

    EXPECT_TRUE(e.t.remove(31u));
    for(uint32_t k : {47u, 16u})
        EXPECT_EQ(value_of(e.t, k), int(k)) << k;
}

//random operations on few keys (many collisions), checked against std::unordered_map
TYPED_TEST(hstable, random_ops_match_std_map)
{
    live::count = 0;
    {
        ENV(live) e;
        std::unordered_map<uint32_t, int> model;
        std::mt19937 rng{1234};
        std::uniform_int_distribution<uint32_t> key_dist{1, 40};
        std::uniform_int_distribution<int>      op_dist {0, 2};

        for(int i = 0; i < 20000; ++i){
            const uint32_t k = key_dist(rng);
            switch(op_dist(rng)){
                case 0:
                    if(!e.t.full() || model.count(k)){
                        const bool added = e.t.insert(k, live{i}) != nullptr;
                        EXPECT_EQ(added, model.emplace(k, i).second);
                    }
                    break;
                case 1:
                    EXPECT_EQ(e.t.remove(k), model.erase(k) == 1);
                    break;
                default:{
                    const live *_p = e.t.find(k);
                    auto it = model.find(k);
                    ASSERT_EQ(_p != nullptr, it != model.end()) << "key " << k << " op " << i;
                    if(_p)
                        EXPECT_EQ(_p->v, it->second);
                }
            }
            ASSERT_EQ(e.t.size(), model.size());
            ASSERT_EQ(live::count, int(model.size()));
        }
        for(auto &kv : model)
            EXPECT_EQ(value_of(e.t, kv.first), kv.second);
    }
    EXPECT_EQ(live::count, 0);
}

TYPED_TEST(hstable, full_table)
{
    ENV(live) e;
    for(uint32_t k = 1; k <= k_capacity; ++k)
        e.t.insert(k * 7, live{int(k)});
    EXPECT_TRUE(e.t.full());
    EXPECT_EQ(e.t.find(1000u), nullptr);              //no empty slot: the search must still end
    EXPECT_EQ(e.t.insert(7u, live{0}), nullptr);      //existing key: no abort, nothing changes
    EXPECT_TRUE(e.t.remove(7u));
    EXPECT_FALSE(e.t.full());
    EXPECT_NE(e.t.insert(1000u, live{5}), nullptr);
}

//every key starts at slot 0: one cluster over the whole table, no empty slot
TYPED_TEST(hstable, full_table_one_cluster)
{
    ENV(live) e;
    for(uint32_t k = 1; k <= k_capacity; ++k)
        e.t.insert(k * 16, live{int(k)});
    EXPECT_TRUE(e.t.full());
    EXPECT_EQ(e.t.find(17u * 16), nullptr);           //same home, not there: the search must end
    EXPECT_EQ(e.t.find(3u), nullptr);                 //another home inside the cluster
    for(uint32_t k = 1; k <= k_capacity; ++k)
        EXPECT_EQ(value_of(e.t, k * 16), int(k)) << k;
    EXPECT_TRUE(e.t.remove(16u));                     //the whole table shifts back
    for(uint32_t k = 2; k <= k_capacity; ++k)
        EXPECT_EQ(value_of(e.t, k * 16), int(k)) << k;
}

TYPED_TEST(hstable, key_zero_is_never_found)
{
    ENV(live) e;
    e.t.insert(16u, live{1});                         //slot 0
    EXPECT_EQ(e.t.find(0u), nullptr);
    EXPECT_FALSE(e.t.remove(0u));
}

TYPED_TEST(hstable, clear_destroys_and_reuses)
{
    live::count = 0;
    ENV(live) e;
    for(uint32_t k = 1; k <= 6; ++k)
        e.t.insert(k, live{int(k)});
    e.t.clear();
    EXPECT_EQ(live::count, 0);
    EXPECT_TRUE(e.t.empty());
    EXPECT_EQ(e.t.find(3u), nullptr);
    e.t.insert(3u, live{30});
    EXPECT_EQ(value_of(e.t, 3u), 30);
    EXPECT_EQ(e.t.size(), 1u);
}

TYPED_TEST(hstable, emplace_without_default_constructor)
{
    ENV(no_default) e;
    no_default *_p = e.t.emplace(4u, 1, 2);
    ASSERT_NE(_p, nullptr);
    EXPECT_EQ(e.t.find(4u)->a, 1);
    EXPECT_EQ(e.t.find(4u)->b, 2);
}

TYPED_TEST(hstable, throwing_constructor_changes_nothing)
{
    ENV(thrower) e;
    e.t.emplace(1u, 10);
    e.t.emplace(2u, 20);
    EXPECT_ANY_THROW(e.t.emplace(17u, -1));   //same home as 1: 2 was shifted to make room
    EXPECT_EQ(e.t.size(), 2u);
    EXPECT_EQ(e.t.find(17u), nullptr);
    EXPECT_EQ(value_of(e.t, 2u), 20);         //the hole was closed again
    EXPECT_NE(e.t.emplace(17u, 30), nullptr);
    EXPECT_EQ(value_of(e.t, 17u), 30);
    EXPECT_EQ(value_of(e.t, 2u),  20);
}



//=======================
//----DEATH
//=======================
TYPED_TEST(hstableDeathTest, insert_key_zero_aborts)
{
    ENV(int) e;
    EXPECT_DEATH(e.t.insert(0u, 1), "");
}

TYPED_TEST(hstableDeathTest, insert_new_key_when_full_aborts)
{
    ENV(int) e;
    for(uint32_t k = 1; k <= k_capacity; ++k)
        e.t.insert(k, 1);
    EXPECT_DEATH(e.t.insert(100u, 1), "");
}



//=======================
//----DHSTABLE
//=======================
TEST(dhstable, never_reserved)
{
    dhstable<int> t;
    EXPECT_EQ(t.capacity(), 0u);
    EXPECT_EQ(t.find(1u), nullptr);
    EXPECT_FALSE(t.remove(1u));
    t.clear();
}

TEST(dhstable, capacity_is_power_of_two_with_headroom)
{
    dhstable<int> t{10};
    EXPECT_EQ(t.capacity(), 16u);                     //min capacity
    t.reserve(0);
    EXPECT_EQ(t.capacity(), 16u);
    t.reserve(14);
    EXPECT_EQ(t.capacity(), 16u);                     //14 = 16 * 7/8
    t.reserve(15);
    EXPECT_EQ(t.capacity(), 32u);
    static_assert(edera::hstable_core::capacity_for(1000) == 2048, "load <= 7/8");
    static_assert(edera::hstable_core::capacity_for(896)  == 1024, "load <= 7/8");
}

TEST(dhstable, reserve_destroys_elements)
{
    live::count = 0;
    dhstable<live> t{5};
    t.insert(1u, live{1});
    t.reserve(20);
    EXPECT_EQ(live::count, 0);
    EXPECT_TRUE(t.empty());
    EXPECT_EQ(t.capacity(), 32u);
}

TEST(dhstable, expand_rehashes_everything)
{
    live::count = 0;
    {
        dhstable<live> t{5};
        const uint32_t keys[] = {5u, 21u, 37u, 6u, 53u, 15u, 31u, 47u, 16u};   //clusters, one wraps
        for(uint32_t k : keys)
            t.insert(k, live{int(k)});
        t.expand(15);
        EXPECT_EQ(t.capacity(), 64u);                 //room for 14 + 15 (not size() + 15)
        EXPECT_EQ(t.size(), 9u);
        for(uint32_t k : keys)
            EXPECT_EQ(value_of(t, k), int(k)) << k;
        EXPECT_EQ(live::count, 9);
    }
    EXPECT_EQ(live::count, 0);

    dhstable<int> empty;
    empty.expand(4);                                  //never reserved: works like reserve
    EXPECT_EQ(empty.capacity(), 16u);
}

TEST(dhstable, sequential_and_random_keys)
{
    dhstable<uint32_t> t{7000};                       //8192 slots, filled to 7/8
    for(uint32_t k = 1; k <= 7000; ++k)
        t.insert(k, k);
    for(uint32_t k = 1; k <= 7000; k += 2)
        EXPECT_TRUE(t.remove(k));
    for(uint32_t k = 1; k <= 7000; ++k)
        EXPECT_EQ(t.contains(k), k % 2 == 0) << k;

    std::mt19937 rng{7};
    std::unordered_map<uint32_t, uint32_t> model;
    dhstable<uint32_t> r{7000};
    while(model.size() < 7000){
        const uint32_t k = rng() | 1u;                //never 0
        if(r.insert(k, k ^ 0x5a5a5a5au) != nullptr)
            model.emplace(k, k ^ 0x5a5a5a5au);
    }
    for(auto &kv : model){
        ASSERT_NE(r.find(kv.first), nullptr);
        EXPECT_EQ(*r.find(kv.first), kv.second);
    }
    size_t removed = 0;
    for(auto &kv : model)
        if((kv.first & 2) && r.remove(kv.first)) ++removed;
    for(auto &kv : model)
        EXPECT_EQ(r.contains(kv.first), (kv.first & 2) == 0);
    EXPECT_EQ(r.size(), model.size() - removed);
}

TEST(dhstable, copy_and_move)
{
    dhstable<std::string> a{7};
    a.insert("x", std::string(100, 'x'));             //heap string: a shallow copy would double free
    a.insert("y", std::string(100, 'y'));

    dhstable<std::string> b{a};
    EXPECT_EQ(*b.find("x"), std::string(100, 'x'));
    b.remove("x");
    EXPECT_NE(a.find("x"), nullptr);                  //deep copy

    dhstable<std::string> c;
    c = a;
    auto &c_alias = c;
    c = c_alias;                                      //self assignment
    EXPECT_EQ(c.size(), 2u);

    dhstable<std::string> d{std::move(a)};
    EXPECT_EQ(a.capacity(), 0u);
    EXPECT_EQ(d.size(), 2u);

    d = std::move(b);
    EXPECT_EQ(d.size(), 1u);
    EXPECT_EQ(*d.find("y"), std::string(100, 'y'));
    auto &d_alias = d;
    d = std::move(d_alias);                           //self move
    EXPECT_EQ(d.size(), 1u);
}



//=======================
//----XHSTABLE
//=======================
//the slots are raw memory: the constructor must empty them
TEST(xhstable, constructor_empties_dirty_memory)
{
    alignas(xhstable<int, 14>) unsigned char buffer[sizeof(xhstable<int, 14>)];
    std::memset(buffer, 0xAB, sizeof(buffer));
    auto *_t = ::new(static_cast<void *>(buffer)) xhstable<int, 14>{};
    EXPECT_EQ(_t->find(0xABABABABu), nullptr);
    EXPECT_NE(_t->insert(3u, 3), nullptr);
    _t->~xhstable();
}

TEST(xhstable, copy_and_move)
{
    xhstable<std::string, 7> a;
    a.insert("x", std::string(100, 'x'));
    a.insert("y", std::string(100, 'y'));

    xhstable<std::string, 7> b{a};
    b.remove("x");
    EXPECT_NE(a.find("x"), nullptr);
    EXPECT_EQ(b.size(), 1u);

    xhstable<std::string, 7> c;
    c.insert("z", "z");
    c = a;
    auto &c_alias = c;
    c = c_alias;                                      //self assignment
    EXPECT_EQ(c.size(), 2u);
    EXPECT_EQ(c.find("z"), nullptr);

    xhstable<std::string, 7> d{std::move(a)};
    EXPECT_TRUE(a.empty());
    EXPECT_EQ(*d.find("x"), std::string(100, 'x'));

    d = std::move(b);
    EXPECT_EQ(d.size(), 1u);
    EXPECT_EQ(*d.find("y"), std::string(100, 'y'));
}



//=======================
//----SUB_HSTABLE
//=======================
TEST(sub_hstable, calculate_table_size)
{
    EXPECT_EQ(sub_hstable<uint64_t>::calculate_table_size(10), 16 * (4 + sizeof(uint64_t)));   //keys + values
    static_assert(sub_hstable<int>::calculate_table_size(100) == 128 * (4 + sizeof(int)), "constexpr");
}

TEST(sub_hstable, allocator_expand_keeps_elements)
{
    blocks_allocator a;
    a.reserve(blocks_allocator::aligned_size(sub_hstable<int>::calculate_table_size(14)));
    sub_hstable<int> t;
    t.reserve(a, 14);
    for(uint32_t k = 1; k <= 10; ++k)
        t.insert(k * 16, int(k));                     //one long cluster
    a.expand(4096);                                   //moves the buffer
    for(uint32_t k = 1; k <= 10; ++k){
        ASSERT_NE(t.find(k * 16), nullptr);
        EXPECT_EQ(*t.find(k * 16), int(k));
    }
}

TEST(sub_hstable, move_and_block_handover)
{
    live::count = 0;
    blocks_allocator a;
    a.reserve(2 * blocks_allocator::aligned_size(sub_hstable<live>::calculate_table_size(14)));
    {
        sub_hstable<live> t;
        t.reserve(a, 14);
        t.insert(3u, live{3});

        sub_hstable<live> m{std::move(t)};
        EXPECT_EQ(t.capacity(), 0u);
        EXPECT_EQ(t.find(3u), nullptr);
        EXPECT_EQ(value_of(m, 3u), 3);

        sub_hstable<live> other;
        other.reserve(a, 14);
        other.insert(4u, live{4});
        other = std::move(m);                         //destroys 4, takes 3
        EXPECT_EQ(live::count, 1);
        EXPECT_EQ(value_of(other, 3u), 3);

        //hand the block over: the receiver sees the same elements
        blocks_allocator::block_info block = other.get_block();
        sub_hstable<live> receiver{block};
        EXPECT_EQ(value_of(receiver, 3u), 3);
        receiver.remove(3u);                          //the block now belongs to receiver
        other = sub_hstable<live>{};                  //drop the old handle without destroying
    }
    EXPECT_EQ(live::count, 0);
}



//=======================
//----HOOKS_HSTABLE
//=======================
TEST(hooks_hstable, handles_share_the_node)
{
    hooks_allocator a;
    a.reserve(4);

    hooks_hstable<int> t;
    EXPECT_FALSE(t.valid());
    t.clear();                                        //null handle: allowed
    t.reserve(a, 5, 42);

    hooks_hstable<int> copy{t};
    copy.insert(9u, 90);
    EXPECT_EQ(*t.find(9u), 90);

    hooks_hstable<int> by_signature, by_index, missing;
    by_signature.initialize_from_signature(a, 42);
    by_index.initialize_from_index(a, 0);
    missing.initialize_from_signature(a, 7);
    EXPECT_EQ(*by_signature.find(9u), 90);
    EXPECT_EQ(*by_index.find(9u), 90);
    EXPECT_FALSE(missing.valid());
}

TEST(hooks_hstable, expand_rehashes_everything)
{
    live::count = 0;
    hooks_allocator a;
    a.reserve(2);
    hooks_hstable<live> t;
    t.reserve(a, 5, 1);
    const uint32_t keys[] = {5u, 21u, 37u, 6u, 53u, 15u, 31u, 47u, 16u};   //clusters, one wraps
    for(uint32_t k : keys)
        t.insert(k, live{int(k)});
    t.expand(10);
    EXPECT_EQ(t.capacity(), 32u);
    EXPECT_EQ(t.size(), 9u);
    for(uint32_t k : keys)
        EXPECT_EQ(value_of(t, k), int(k)) << k;
    EXPECT_EQ(live::count, 9);

    hooks_hstable<live> other;                        //another handle sees the new buffer
    other.initialize_from_signature(a, 1);
    EXPECT_EQ(value_of(other, 15u), 15);

    t.reserve(a, 3, 2);                               //second reserve: same node, new signature
    EXPECT_EQ(live::count, 0);
    EXPECT_EQ(a.size(), 1u);
    EXPECT_EQ(t.capacity(), 16u);
    hooks_hstable<live> renamed;
    renamed.initialize_from_signature(a, 2);
    EXPECT_TRUE(renamed.valid());
}



//=====================================================================================
//----THREADS: one shared table, protected by an external lock (the documented use)
//=====================================================================================
namespace {
    //the writer inserts and removes keys, the reader checks that a found key has its value;
    //writer and reader may be the same table or two handles on the same node
    template <typename W, typename R, typename LOCK>
    void writer_reader(W &writer_table, R &reader_table, LOCK make_lock){
        constexpr uint32_t numof_keys = 20;   //tables reserved for 20: capacity 32
        constexpr int      rounds     = 300;
        std::atomic<bool> done{false};

        std::thread writer{[&]{
            for(int r = 0; r < rounds; ++r){
                for(uint32_t k = 1; k <= numof_keys; ++k){
                    auto lock = make_lock();
                    writer_table.insert(k * 32, std::to_string(k));   //all in one cluster: remove shifts them
                }
                for(uint32_t k = 1; k <= numof_keys; k += 2){
                    auto lock = make_lock();
                    writer_table.remove(k * 32);
                }
            }
            done.store(true);
        }};
        std::thread reader{[&]{
            while(!done.load()){
                for(uint32_t k = 1; k <= numof_keys; ++k){
                    auto lock = make_lock();
                    if(const std::string *_s = reader_table.find(k * 32))
                        EXPECT_EQ(*_s, std::to_string(k));
                }
            }
        }};
        writer.join(); reader.join();
    }
}//{}

TEST(hstable_threads, shared_dhstable_with_external_lock)
{
    dhstable<std::string> t{20};
    std::mutex m;
    writer_reader(t, t, [&]{ return std::unique_lock<std::mutex>{m}; });
    EXPECT_EQ(t.size(), 10u);
}

TEST(hstable_threads, shared_xhstable_with_external_lock)
{
    xhstable<std::string, 20> t;
    std::mutex m;
    writer_reader(t, t, [&]{ return std::unique_lock<std::mutex>{m}; });
    EXPECT_EQ(t.size(), 10u);
}

TEST(hstable_threads, hooks_handles_on_one_node_with_external_lock)
{
    hooks_allocator a;
    a.reserve(1);
    hooks_hstable<std::string> writer_handle;
    writer_handle.reserve(a, 20, 1);
    hooks_hstable<std::string> reader_handle;
    reader_handle.initialize_from_signature(a, 1);

    std::mutex m;
    writer_reader(writer_handle, reader_handle, [&]{ return std::unique_lock<std::mutex>{m}; });
    EXPECT_EQ(reader_handle.size(), 10u);
    writer_handle.clear();
}

TEST(hstable_threads, hooks_find_by_signature_while_reserving)
{
    constexpr size_t numof_nodes = 2000;
    hooks_allocator allocator;
    allocator.reserve(numof_nodes);

    std::atomic<bool> done{false};
    std::thread writer([&](){
        for(size_t i = 0; i < numof_nodes; ++i){
            hooks_hstable<int> t;
            t.reserve(allocator, 3, uint32_t(i + 1));
        }
        done.store(true);
    });
    size_t found = 0;
    while(!done.load()){
        hooks_hstable<int> t;
        t.initialize_from_signature(allocator, 1);    //only the lookup: the slots may still be in reserve()
        found += t.valid() ? 1 : 0;
    }
    (void)found;
    writer.join();

    hooks_hstable<int> last;
    last.initialize_from_signature(allocator, uint32_t(numof_nodes));
    EXPECT_TRUE(last.valid());
}

//one thread expands the allocator (moves the buffer), the others search under shared_access
TEST(hstable_threads, sub_readers_with_shared_access_survive_concurrent_expand)
{
    constexpr size_t rounds = 200;
    blocks_allocator a;
    a.reserve(blocks_allocator::aligned_size(sub_hstable<int>::calculate_table_size(23)));
    sub_hstable<int> t;
    t.reserve(a, 23);
    for(uint32_t k = 1; k <= 20; ++k)
        t.insert(k, int(k) * 10);

    std::vector<std::thread> threads;
    for(size_t id = 0; id < 3; ++id){
        threads.emplace_back([&, id]{
            for(size_t r = 0; r < rounds; ++r){
                if(id == 0){
                    a.expand(64);
                }else{
                    auto guard = a.shared_access();
                    for(uint32_t k = 1; k <= 20; ++k)
                        EXPECT_EQ(*t.find(k), int(k) * 10);
                }
            }
        });
    }
    for(auto &th : threads)
        th.join();
}
