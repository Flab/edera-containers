//
// Created by Fabio Gagliardi on 29/09/18.
//

#ifndef EDERA_FIX_HSTABLE_H
#define EDERA_FIX_HSTABLE_H

#include <type_traits>
#include <utility>

#include "edera/hash_table/hstable_core.h"

namespace edera{


    //=====================================================================================
    //  xhstable<T, N>: hash table for up to N elements, memory inside the object
    //
    //  KEYS: uint32_t hashes, 0 reserved; a const char* key is hashed with hash_sdbm
    //        (see hstable_core.h: two strings with the same hash are the same key)
    //
    //  CAPACITY
    //  - capacity() = slots: the smallest power of two keeping N elements at load <= 7/8
    //  - insert()/emplace() of a new key in a full table abort (check full())
    //  - insert() of a key already there returns nullptr and keeps the old value
    //
    //  POINTERS: find()/insert() return T*: valid until the next insert(), remove() or
    //            clear() (insert and remove move the elements of a cluster)
    //
    //  SIZE AND MOVE
    //  - sizeof(xhstable) ~ capacity() * (4 + sizeof(T)): a large N as a local variable
    //    can overflow the stack
    //  - copy and move are O(capacity)
    //
    //  THREAD SAFETY: not thread-safe. Protect a shared xhstable with an external lock.
    //=====================================================================================
    template <typename T, size_t N>
    class xhstable
    {
        static_assert(N > 0, "xhstable: N must be greater than 0");
        static_assert(alignof(T) <= EDERA_CACHE_LINE_SIZE, "xhstable: alignof(T) must be <= EDERA_CACHE_LINE_SIZE");

        EDERA_STATIC_CONSTEXPR size_t k_capacity  = hstable_core::capacity_for(N);
        EDERA_STATIC_CONSTEXPR size_t k_alignment = alignof(T) > alignof(uint32_t) ? alignof(T) : alignof(uint32_t);

        using view = hstable_core::view<T>;

    public:
        //===============
        //----DEFAULT
        //===============
        xhstable(){
            hstable_core::init(_view());
        }//()

        ~xhstable(){
            hstable_core::clear(_view(), m_size);
        }//()



        //====================
        //----CONSTRUCTORS
        //====================
        xhstable(const xhstable &_t)
            :xhstable()   //delegating: if a copy throws, the destructor cleans up what was built
        {
            hstable_core::copy_all(_view(), m_size, _t._view());
        }//()

        xhstable(xhstable &&_t)noexcept(std::is_nothrow_move_constructible<T>::value)
            :xhstable()
        {
            _move_from(_t);
        }//()



        //========================
        //----ASSIGN OPERATORS
        //========================
        xhstable& operator =(const xhstable &_t){
            if(this != &_t){
                hstable_core::clear(_view(), m_size);
                hstable_core::copy_all(_view(), m_size, _t._view());
            }//-
            return *this;
        }//()

        xhstable& operator =(xhstable &&_t)noexcept(std::is_nothrow_move_constructible<T>::value){
            if(this != &_t){
                hstable_core::clear(_view(), m_size);
                _move_from(_t);
            }//-
            return *this;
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
        bool remove(const char *_key){ return hstable_core::remove(_view(), m_size, hash_utils::hash_sdbm(_key)); }
        bool remove(uint32_t key)    { return hstable_core::remove(_view(), m_size, key); }

        void clear(){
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
        size_t capacity()const{ return k_capacity; }
        bool   empty()const   { return m_size == 0; }
        bool   full()const    { return m_size == k_capacity; }




    private:
        view _view()const{
            return view{const_cast<unsigned char *>(m_data), k_capacity};   //const tables only read through it
        }//()

        template <typename... ARGS>
        T* _emplace(uint32_t key, ARGS &&...args){
            return hstable_core::emplace(_view(), m_size, key, std::forward<ARGS>(args)...);
        }//()

        T* _find(uint32_t key)const{
            const view v = _view();
            const size_t i = hstable_core::find(v, key);
            return i == k_capacity ? nullptr : v.value(i);
        }//()

        //same capacity: every element goes to the same slot
        void _move_from(xhstable &_t){
            const view v = _view(), src = _t._view();
            for(size_t i = 0; i < k_capacity; ++i){
                if(src.keys[i] != 0){
                    ::new(static_cast<void *>(v.values + i)) T(std::move(*src.value(i)));
                    v.keys[i] = src.keys[i];
                    ++m_size;
                }//-
            }//-
            hstable_core::clear(src, _t.m_size);
        }//()

    private:
        alignas(k_alignment) unsigned char m_data[hstable_core::bytes_for<T>(k_capacity)];
        size_t m_size = 0;
    };//[]

}//{}

#endif //EDERA_FIX_HSTABLE_H
