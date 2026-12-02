//
// Created by Fabio Gagliardi on 03/09/18.
//

#ifndef EDERA_OBJECT_POOL_H
#define EDERA_OBJECT_POOL_H

#include <initializer_list>
#include <new>
#include <type_traits>
#include <utility>

#include "edera/allocators/pool_allocator.h"
#include "edera/array/dyn_array.h"


namespace edera{


    //=====================================================================================
    //  object_pool: objects of different types in one fixed, pre-declared space
    //  - reserve() declares every type and how many objects of that type can live together
    //  - allocate<T>() builds a T, deallocate() destroys it: any order
    //  - the memory is managed by a pool_allocator, object_pool builds and destroys the objects
    //  COPY: forbidden, move allowed
    //  THREAD SAFETY (the pool_allocator locks, see pool_allocator.h)
    //  - allocate<T>(), deallocate(), size<T>() and empty() are thread-safe: many threads
    //    can build and destroy objects in the same pool
    //  - objects never move: using an object needs no lock of the pool (an object shared
    //    by threads needs its own lock)
    //  - reserve(), clear(), move and the destructor: no other thread may use the pool meanwhile
    //=====================================================================================
    class object_pool
    {
    public:
        typedef void (*destroy_fn_t)(void *_obj);

        //==========================
        //----TYPE LAYOUT
        //==========================
        //build it with object_pool::layout<T>(count)
        struct type_layout
        {
            pool_allocator::region_layout region;
            destroy_fn_t                  _destroy;   //nullptr for trivially destructible types
        };//[]

        template <typename T>
        EDERA_STATIC_INLINE type_layout layout(size_t count){
            static_assert(!std::is_reference<T>::value && !std::is_array<T>::value, "object_pool: T must be an object type");
            type_layout result{pool_allocator::layout<T>(count), nullptr};
            if constexpr (!std::is_trivially_destructible<T>::value){
                result._destroy = [](void *_obj){ static_cast<T*>(_obj)->~T(); };
            }//-
            return result;
        }//()




    public:
        //===============
        //----DEFAULT
        //===============
        object_pool()
                :m_pool    {}
                ,m_destroy {}
        {}//()

        ~object_pool(){
            clear();
        }//()




        //====================
        //----COPY|MOVE
        //====================
        object_pool(const object_pool &) = delete;
        object_pool& operator =(const object_pool &) = delete;

        object_pool(object_pool &&_a)noexcept
                :m_pool    {std::move(_a.m_pool)}
                ,m_destroy {std::move(_a.m_destroy)}
        {}//()

        object_pool& operator =(object_pool &&_a)noexcept {
            if(this != &_a){
                clear();   //destroy the current objects before taking the new ones
                m_pool    = std::move(_a.m_pool);
                m_destroy = std::move(_a.m_destroy);
            }//-
            return *this;
        }//()




        //===========================
        //----RESERVE LAYOUT
        //===========================
        //reserve restarts from scratch: live objects are destroyed first
        void reserve(const type_layout *_layouts, size_t numof_layouts)
        {
            EDERA_MEM_ASSERT(_layouts != nullptr && numof_layouts > 0);
            clear();

            darray<pool_allocator::region_layout> regions;
            regions.reserve(numof_layouts);
            m_destroy.reserve(numof_layouts);
            for(size_t i = 0; i < numof_layouts; ++i){
                regions.push(_layouts[i].region);
                m_destroy.push(_layouts[i]._destroy);   //same order as the pool regions
            }//-

            m_pool.reserve(regions.data(), numof_layouts);
        }//()

        void reserve(std::initializer_list<type_layout> _layouts){
            reserve(_layouts.begin(), _layouts.size());
        }//()

        template <size_t N>
        void reserve(const type_layout (&_layouts)[N]){
            reserve(_layouts, N);
        }//()




        //=======================
        //----ALLOCATE DATA
        //=======================
        template <typename T, typename... ARGS>
        T* allocate(ARGS &&...args)
        {
            const size_t region_index = _region_of<T>();
            void *_slot = m_pool.allocate(region_index);
            slot_guard guard{m_pool, region_index, _slot, false};

            T *_obj = nullptr;
            if constexpr (std::is_constructible<T, ARGS...>::value){
                _obj = ::new(_slot) T(std::forward<ARGS>(args)...);
            }
            else{
                _obj = ::new(_slot) T{std::forward<ARGS>(args)...};   //aggregates
            }//-

            guard.committed = true;
            return _obj;
        }//()


        template <typename T>
        void deallocate(T *_obj)
        {
            const size_t region_index = _region_of<T>();
            const size_t index = m_pool.slot_index(region_index, _obj);   //validates the pointer before destroying anything
            _obj->~T();
            m_pool.deallocate_index(region_index, index);
        }//()




        //==================
        //----CLEAR DATA
        //==================
        //destroys every live object, the layout is kept
        void clear()
        {
            const size_t numof_regions = m_pool.numof_regions();
            for(size_t i = numof_regions; i > 0; --i){
                const destroy_fn_t _destroy = m_destroy[i - 1];
                if(_destroy == nullptr || m_pool.size(i - 1) == 0){
                    continue;
                }//-
                for(size_t k = m_pool.capacity(i - 1); k > 0; --k){
                    if(m_pool.is_allocated(i - 1, k - 1)){
                        _destroy(m_pool.slot(i - 1, k - 1));
                    }//-
                }//-
            }//-
            m_pool.reset();
        }//()




        //============
        //----INFO
        //============
        template <typename T>
        EDERA_INLINE bool contains_type()const{
            return m_pool.find_region(type_id<T>()) < m_pool.numof_regions();
        }//()

        template <typename T>
        EDERA_INLINE size_t capacity()const{
            return m_pool.capacity(_region_of<T>());
        }//()

        template <typename T>
        EDERA_INLINE size_t size()const{
            return m_pool.size(_region_of<T>());
        }//()

        EDERA_INLINE bool empty()const{
            return m_pool.empty();
        }//()

        EDERA_INLINE size_t numof_types()const{
            return m_pool.numof_regions();
        }//()

        EDERA_INLINE size_t allocation_size()const{
            return m_pool.allocation_size();
        }//()




        //============
        //----LOG
        //============
        void log(){
            m_pool.memory_log();
        }//()
        void log(const char *_file){
            m_pool.memory_log(_file);
        }//()




    private:
        //gives the slot back if the constructor of T throws (no try/catch: works with -fno-exceptions)
        struct slot_guard
        {
            pool_allocator &_pool;
            size_t          region_index;
            void           *_slot;
            bool            committed;
            ~slot_guard(){
                if(!committed){
                    _pool.deallocate(region_index, _slot);
                }//-
            }//()
        };//[]

        template <typename T>
        size_t _region_of()const{
            const size_t region_index = m_pool.find_region(type_id<T>());
            EDERA_MEM_ASSERT(region_index < m_pool.numof_regions());   //type not declared at reserve
            return region_index;
        }//()


    private:
        pool_allocator       m_pool;
        darray<destroy_fn_t> m_destroy;   //one per region, same order
    };//[]

}//{}



#endif //EDERA_OBJECT_POOL_H
