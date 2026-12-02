//
// edera - tests for edera/pool/object_pool.h
//

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>
#include <string>
#include <type_traits>

#include "edera/pool/object_pool.h"

using edera::object_pool;



namespace {
    struct transform { float x, y, z; };                //aggregate: built with braces
    struct alignas(32) simd_block { float lanes[8]; };

    struct counted
    {
        static int live;
        int value;
        explicit counted(int v) : value(v) { ++live; }
        ~counted(){ --live; }
    };
    int counted::live = 0;

    struct construction_failed {};
    struct thrower
    {
        explicit thrower(bool fail){ if (fail) throw construction_failed{}; }
    };
}



//=======================
//----TYPE ID
//=======================
TEST(type_id, unique_per_type)
{
    static_assert(edera::type_id<int>() == edera::type_id<int>(), "");
    EXPECT_NE(edera::type_id<int>(), edera::type_id<float>());
    EXPECT_NE(edera::type_id<int>(), edera::type_id<unsigned>());
    EXPECT_EQ(edera::type_id<const int>(), edera::type_id<int>());   //cv ignored
}



//=======================
//----RESERVE
//=======================
TEST(object_pool, reserve_with_initializer_list)
{
    object_pool d;
    d.reserve({
        object_pool::layout<transform>(100),
        object_pool::layout<std::string>(8),
    });
    EXPECT_EQ(d.numof_types(), 2u);
    EXPECT_EQ(d.capacity<transform>(), 100u);
    EXPECT_EQ(d.capacity<std::string>(), 8u);
    EXPECT_EQ(d.size<transform>(), 0u);
    EXPECT_TRUE(d.empty());
    EXPECT_TRUE(d.contains_type<std::string>());
    EXPECT_FALSE(d.contains_type<double>());
}

TEST(object_pool, reserve_with_static_array)
{
    const object_pool::type_layout layouts[] = {
        object_pool::layout<int>(4),
        object_pool::layout<double>(2),
    };
    object_pool d;
    d.reserve(layouts);
    EXPECT_EQ(d.numof_types(), 2u);
    EXPECT_EQ(d.capacity<double>(), 2u);
}

TEST(object_pool_death, reserve_rejects_bad_layouts)
{
    object_pool d;
    EXPECT_DEATH(d.reserve({object_pool::layout<int>(2), object_pool::layout<int>(3)}), "MEMORY ERROR");   //declared twice
    EXPECT_DEATH(d.reserve({object_pool::layout<int>(0)}), "MEMORY ERROR");                               //no room
    EXPECT_DEATH(d.reserve({object_pool::layout<int>(SIZE_MAX / 2)}), "MEMORY ERROR");                    //size overflow
}



//=======================
//----ALLOCATE
//=======================
TEST(object_pool, allocate_builds_objects)
{
    object_pool d;
    d.reserve({object_pool::layout<transform>(2), object_pool::layout<std::string>(2)});

    transform *_t = d.allocate<transform>(1.0f, 2.0f, 3.0f);
    EXPECT_EQ(_t->y, 2.0f);

    std::string *_s = d.allocate<std::string>(size_t(100), 'x');   //std::string(100, 'x')
    EXPECT_EQ(*_s, std::string(100, 'x'));
    EXPECT_EQ(d.size<std::string>(), 1u);
    EXPECT_FALSE(d.empty());
}

TEST(object_pool, regions_are_aligned)
{
    object_pool d;
    d.reserve({object_pool::layout<char>(3), object_pool::layout<double>(2), object_pool::layout<simd_block>(2)});
    d.allocate<char>('a');
    double     *_d = d.allocate<double>(1.0);
    simd_block *_b = d.allocate<simd_block>();
    EXPECT_EQ(reinterpret_cast<uintptr_t>(_d) % alignof(double), 0u);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(_b) % 32, 0u);
    _b->lanes[7] = 1.0f;                                           //UBSan: no misaligned store
}

TEST(object_pool, slots_are_contiguous_in_order)
{
    object_pool d;
    d.reserve({object_pool::layout<int>(3)});
    int *_a = d.allocate<int>(1);
    int *_b = d.allocate<int>(2);
    EXPECT_EQ(_b, _a + 1);
}

TEST(object_pool_death, allocate_checks)
{
    object_pool d;
    d.reserve({object_pool::layout<int>(1)});
    d.allocate<int>(1);
    EXPECT_DEATH(d.allocate<int>(2), "MEMORY ERROR");      //region full
    EXPECT_DEATH(d.allocate<float>(2.0f), "MEMORY ERROR"); //type not declared
}



//=======================
//----DEALLOCATE
//=======================
TEST(object_pool, deallocate_in_any_order_and_reuse)
{
    object_pool d;
    d.reserve({object_pool::layout<std::string>(3)});
    std::string *_a = d.allocate<std::string>("a");
    std::string *_b = d.allocate<std::string>("b");
    std::string *_c = d.allocate<std::string>("c");

    d.deallocate(_b);                                       //middle one
    EXPECT_EQ(d.size<std::string>(), 2u);
    std::string *_e = d.allocate<std::string>("e");
    EXPECT_EQ(_e, _b);                                      //freed slot reused
    EXPECT_EQ(*_a, "a");
    EXPECT_EQ(*_c, "c");

    d.deallocate(_a);
    d.deallocate(_c);
    d.deallocate(_e);
    EXPECT_TRUE(d.empty());
}

TEST(object_pool, deallocate_destroys)
{
    counted::live = 0;
    object_pool d;
    d.reserve({object_pool::layout<counted>(2)});
    counted *_c = d.allocate<counted>(5);
    EXPECT_EQ(counted::live, 1);
    d.deallocate(_c);
    EXPECT_EQ(counted::live, 0);
}

TEST(object_pool_death, deallocate_checks)
{
    object_pool d;
    d.reserve({object_pool::layout<int>(2), object_pool::layout<double>(2)});
    int *_i = d.allocate<int>(1);
    d.deallocate(_i);
    EXPECT_DEATH(d.deallocate(_i), "MEMORY ERROR");         //double deallocate

    int outside = 0;
    EXPECT_DEATH(d.deallocate(&outside), "MEMORY ERROR");   //not a slot of the region

    int *_j = d.allocate<int>(2);
    EXPECT_DEATH(d.deallocate(reinterpret_cast<int*>(reinterpret_cast<char*>(_j) + 1)), "MEMORY ERROR");   //not a slot start
}



//a bad pointer must abort BEFORE its destructor runs on memory that is not an object
namespace{
    bool g_armed = false;   //set only inside the death test child
    struct loud_destructor{
        int v = 0;
        ~loud_destructor(){
            if(g_armed){ std::fputs("DESTRUCTOR RAN\n", stderr); std::abort(); }
        }
    };
}//{}

TEST(object_pool_death, deallocate_checks_before_destroying)
{
    object_pool d;
    d.reserve({object_pool::layout<loud_destructor>(2)});
    loud_destructor *_a = d.allocate<loud_destructor>();
    loud_destructor outside;
    EXPECT_DEATH({ g_armed = true; d.deallocate(reinterpret_cast<loud_destructor*>(reinterpret_cast<char*>(_a) + 1)); }, "MEMORY ERROR");
    EXPECT_DEATH({ g_armed = true; d.deallocate(&outside); }, "MEMORY ERROR");
}



//=======================
//----CLEAR & LIFETIME
//=======================
TEST(object_pool, clear_destroys_live_objects_and_keeps_layout)
{
    counted::live = 0;
    object_pool d;
    d.reserve({object_pool::layout<counted>(4), object_pool::layout<int>(4)});
    counted *_a = d.allocate<counted>(1);
    d.allocate<counted>(2);
    d.allocate<counted>(3);
    d.deallocate(_a);
    d.allocate<int>(7);
    EXPECT_EQ(counted::live, 2);

    d.clear();
    EXPECT_EQ(counted::live, 0);
    EXPECT_TRUE(d.empty());
    EXPECT_EQ(d.capacity<counted>(), 4u);                   //layout kept
    d.allocate<counted>(4);
    EXPECT_EQ(counted::live, 1);
    d.clear();
}

TEST(object_pool, destructor_destroys_live_objects)
{
    counted::live = 0;
    {
        object_pool d;
        d.reserve({object_pool::layout<counted>(2), object_pool::layout<std::string>(1)});
        d.allocate<counted>(1);
        d.allocate<std::string>(size_t(100), 'x');          //LeakSanitizer reports it if not destroyed
    }
    EXPECT_EQ(counted::live, 0);
}

TEST(object_pool, reserve_again_destroys_and_restarts)
{
    counted::live = 0;
    object_pool d;
    d.reserve({object_pool::layout<counted>(2)});
    d.allocate<counted>(1);
    d.reserve({object_pool::layout<int>(5)});
    EXPECT_EQ(counted::live, 0);
    EXPECT_EQ(d.numof_types(), 1u);
    EXPECT_FALSE(d.contains_type<counted>());
}



//=======================
//----COPY & MOVE
//=======================
TEST(object_pool, copy_is_forbidden)
{
    static_assert(!std::is_copy_constructible<object_pool>::value, "");
    static_assert(!std::is_copy_assignable<object_pool>::value, "");
}

TEST(object_pool, move_keeps_objects_in_place)
{
    object_pool a;
    a.reserve({object_pool::layout<std::string>(2)});
    std::string *_s = a.allocate<std::string>(size_t(100), 'x');

    object_pool b(std::move(a));
    EXPECT_EQ(b.size<std::string>(), 1u);
    EXPECT_EQ(*_s, std::string(100, 'x'));                  //the buffer moved, the object did not
    EXPECT_EQ(a.numof_types(), 0u);

    object_pool c;
    c.reserve({object_pool::layout<std::string>(1)});
    c.allocate<std::string>(size_t(100), 'y');              //destroyed by the move assignment
    c = std::move(b);
    EXPECT_EQ(*_s, std::string(100, 'x'));
    c.deallocate(_s);
    EXPECT_TRUE(c.empty());
}



//=======================
//----EXCEPTION SAFETY
//=======================
TEST(object_pool_exceptions, failed_construction_keeps_the_slot_free)
{
    object_pool d;
    d.reserve({object_pool::layout<thrower>(1)});
    EXPECT_THROW(d.allocate<thrower>(true), construction_failed);
    EXPECT_EQ(d.size<thrower>(), 0u);
    d.allocate<thrower>(false);                             //the only slot is still available
    EXPECT_EQ(d.size<thrower>(), 1u);
}



//=======================
//----THREADS
//=======================
//one shared pool, no external lock: threads build and destroy objects of two types at once
TEST(object_pool_threads, shared_pool_allocate_and_deallocate)
{
    const int numof_threads = 4;
    const int per_thread    = 64;
    const int rounds        = 200;
    object_pool d;
    d.reserve({object_pool::layout<transform>(numof_threads * per_thread),
               object_pool::layout<std::string>(numof_threads * per_thread)});

    auto worker = [&](int t){
        std::vector<transform*>   ts;
        std::vector<std::string*> ss;
        for(int r = 0; r < rounds; ++r){
            for(int i = 0; i < per_thread; ++i){
                ts.push_back(d.allocate<transform>(float(t), float(i), 0.f));
                ss.push_back(d.allocate<std::string>(std::to_string(t * 1000 + i)));
            }
            for(int i = 0; i < per_thread; ++i){
                EXPECT_EQ(ts[i]->x, float(t));                       //no other thread got the slot
                EXPECT_EQ(*ss[i], std::to_string(t * 1000 + i));
                d.deallocate(ts[i]);
                d.deallocate(ss[i]);
            }
            ts.clear();
            ss.clear();
        }
    };
    std::vector<std::thread> threads;
    for(int t = 0; t < numof_threads; ++t)
        threads.emplace_back(worker, t);
    for(auto &th : threads)
        th.join();

    EXPECT_TRUE(d.empty());
    EXPECT_EQ(d.size<transform>(), 0u);
}
