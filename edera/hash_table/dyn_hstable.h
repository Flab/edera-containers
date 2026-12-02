//
// Created by Fabio Gagliardi on 07/09/18.
//

#ifndef EDERA_DYN_HSTABLE_H
#define EDERA_DYN_HSTABLE_H

#include <utility>

#include "edera/hash_table/hstable_core.h"

namespace edera{


    //=====================================================================================
    //  dhstable<T>: hash table on the heap
    //
    //  KEYS: uint32_t hashes, 0 reserved; a const char* key is hashed with hash_sdbm
    //        (see hstable_core.h: two strings with the same hash are the same key)
    //
    //  CAPACITY
    //  memory is reserved once (reserve), then used as it is, like darray:
    //  - reserve(n): capacity() = slots, the smallest power of two keeping n elements at
    //    load <= 7/8 (memory: capacity() * (4 + sizeof(T)) bytes)
    //  - insert()/emplace() never allocate: a new key in a full table aborts (check full())
    //  - growth is always explicit: expand(n) rehashes every element into room for
    //    n more elements than the current capacity holds at load 7/8
    //  - insert() of a key already there returns nullptr and keeps the old value
    //
    //  INVALIDATION
    //  - pointers from find()/insert() stay valid until the next insert(), remove(),
    //    clear(), reserve() or expand() (insert and remove move the elements of a cluster)
    //  - reserve() destroys every element and restarts from scratch
    //
    //  copy: deep, same capacity; move: O(1), the source is left with no memory
    //
    //  THREAD SAFETY: not thread-safe. Protect a shared dhstable with an external lock.
    //=====================================================================================
    template <typename T>
    class dhstable
    {
        static_assert(alignof(T) <= EDERA_CACHE_LINE_SIZE, "dhstable: alignof(T) must be <= EDERA_CACHE_LINE_SIZE");

        using view = hstable_core::view<T>;

    public:
        //===============
        //----DEFAULT
        //===============
        dhstable() = default;

        ~dhstable(){
            _release();
        }//()

        explicit dhstable(size_t numof_elements){
            reserve(numof_elements);
        }//()



        //====================
        //----CONSTRUCTORS
        //====================
        dhstable(const dhstable &_t)
            :dhstable()   //delegating: if a copy throws, the destructor cleans up what was built
        {
            _copy_from(_t);
        }//()

        dhstable(dhstable &&_t)noexcept
            :m_data    {_t.m_data}
            ,m_capacity{_t.m_capacity}
            ,m_size    {_t.m_size}
        {
            _t._forget();
        }//()



        //========================
        //----ASSIGN OPERATORS
        //========================
        dhstable& operator =(const dhstable &_t){
            if(this != &_t){
                _release();
                _copy_from(_t);
            }//-
            return *this;
        }//()

        dhstable& operator =(dhstable &&_t)noexcept{
            if(this != &_t){
                _release();
                m_data     = _t.m_data;
                m_capacity = _t.m_capacity;
                m_size     = _t.m_size;
                _t._forget();
            }//-
            return *this;
        }//()




        //===========================
        //----ALLOCATE RAW MEMORY
        //===========================
        //destroys every element and reserves room for numof_elements
        void reserve(size_t numof_elements){
            _release();
            _allocate(hstable_core::capacity_for(numof_elements));
        }//()


        //rehashes every element into a new buffer with room for numof_elements more
        void expand(size_t numof_elements){
            dhstable grown;
            grown._allocate(hstable_core::capacity_for(mem::checked_add(m_capacity / 8 * 7, numof_elements)));
            if(m_data)
                hstable_core::move_all(grown._view(), grown.m_size, _view(), m_size);
            *this = std::move(grown);
        }//()




        //==============
        //----INSERT
        //==============
        //nullptr if the key is already there (the old value is kept)
        T* insert(const char *_key, const T &_value){ return _emplace(hash_utils::hash_sdbm(_key), _value); }
        T* insert(const char *_key, T &&_value)     { return _emplace(hash_utils::hash_sdbm(_key), std::move(_value)); }
        T* insert(uint32_t key, const T &_value)    { return _emplace(key, _value); }
        T* insert(uint32_t key, T &&_value)         { return _emplace(key, std::move(_value)); }

        //builds the element in place from the constructor arguments
        template <typename... ARGS>
        T* emplace(uint32_t key, ARGS &&...args){
            return _emplace(key, std::forward<ARGS>(args)...);
        }//()




        //==============
        //----REMOVE
        //==============
        //false if the key is not there
        bool remove(const char *_key){ return _remove(hash_utils::hash_sdbm(_key)); }
        bool remove(uint32_t key)    { return _remove(key); }

        //destroys every element, keeps the memory
        void clear(){
            if(m_data)
                hstable_core::clear(_view(), m_size);
        }//()




        //================
        //----GET DATA
        //================
        //nullptr if the key is not there
        T*       find(const char *_key)     { return _find(hash_utils::hash_sdbm(_key)); }
        const T* find(const char *_key)const{ return _find(hash_utils::hash_sdbm(_key)); }
        T*       find(uint32_t key)         { return _find(key); }
        const T* find(uint32_t key)const    { return _find(key); }

        bool contains(const char *_key)const{ return _find(hash_utils::hash_sdbm(_key)) != nullptr; }
        bool contains(uint32_t key)const    { return _find(key) != nullptr; }




        //=============
        //----INFO
        //=============
        size_t size()const    { return m_size; }
        size_t capacity()const{ return m_capacity; }
        bool   empty()const   { return m_size == 0; }
        bool   full()const    { return m_size == m_capacity; }




    private:
        view _view()const{
            return view{m_data, m_capacity};
        }//()

        template <typename... ARGS>
        T* _emplace(uint32_t key, ARGS &&...args){
            EDERA_MEM_ASSERT(m_data != nullptr);   //reserve the table first
            return hstable_core::emplace(_view(), m_size, key, std::forward<ARGS>(args)...);
        }//()

        bool _remove(uint32_t key){
            return m_data ? hstable_core::remove(_view(), m_size, key) : false;
        }//()

        T* _find(uint32_t key)const{
            if(m_data == nullptr)
                return nullptr;
            const view v = _view();
            const size_t i = hstable_core::find(v, key);
            return i == m_capacity ? nullptr : v.value(i);
        }//()

        //empty slots, the table must hold no memory
        void _allocate(size_t capacity){
            m_data     = mem::allocate_align(hstable_core::bytes_for<T>(capacity), EDERA_CACHE_LINE_SIZE);
            m_capacity = capacity;
            hstable_core::init(_view());
        }//()

        void _copy_from(const dhstable &_t){
            if(_t.m_data == nullptr)
                return;
            _allocate(_t.m_capacity);
            hstable_core::copy_all(_view(), m_size, _t._view());   //same capacity: same slots
        }//()

        //destroys the elements and frees the memory
        void _release(){
            if(m_data){
                hstable_core::clear(_view(), m_size);
                mem::deallocate_align(m_data);
                _forget();
            }//-
        }//()

        void _forget(){
            m_data     = nullptr;
            m_capacity = 0;
            m_size     = 0;
        }//()

    private:
        void  *m_data     = nullptr;
        size_t m_capacity = 0;
        size_t m_size     = 0;
    };//[]

}//{}

#endif //EDERA_DYN_HSTABLE_H
