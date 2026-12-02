//
// Created by Fabio Gagliardi on 02/12/18.
//

#ifndef EDERA_HSTABLE_CORE_H
#define EDERA_HSTABLE_CORE_H

#include <cstdint>
#include <cstring>
#include <new>
#include <type_traits>
#include <utility>

#include "edera/memory/hash_utils.h"

namespace edera{


    //=====================================================================================
    //  hstable_core: open addressing shared by every hash table
    //  (dhstable, xhstable, sub_hstable, hooks_hstable). Each table owns only its memory.
    //
    //  KEYS
    //  - a key is a uint32_t hash: two strings with the same hash are the same key
    //  - key 0 marks an empty slot: insert(0) aborts, find(0) returns nullptr
    //    (hash_utils::hash_sdbm never returns 0)
    //  - the home slot is the low bits of the key (like std::unordered_map with power of two
    //    buckets): hashes and sequential integers spread well; integers that differ only in
    //    the high bits (e.g. multiples of 1024) collide: hash them first (hash_utils)
    //
    //  LAYOUT: one buffer [ capacity keys (uint32_t) | capacity values (T) ]
    //  - a search reads only the keys: 16 per cache line
    //  - values are raw memory: only live elements are constructed, T needs no default ctor
    //
    //  PROBING
    //  - capacity is a power of two >= 16: home slot = key & (capacity - 1), no division
    //  - Robin Hood linear probing: a cluster is kept sorted by home slot, so a missing key
    //    is detected at the first element whose home is past its own
    //  - remove() uses backward shift deletion: no tombstones
    //  - remove(), insert() and expand() move elements: T's move (or copy) constructor must
    //    not throw, a throw there leaves the table broken (caller's responsibility)
    //=====================================================================================
    struct hstable_core
    {
        EDERA_STATIC_CONSTEXPR size_t min_capacity = 16;                 //keys block = 64 bytes: values start cache aligned
        EDERA_STATIC_CONSTEXPR size_t max_capacity = size_t(1) << 31;


        //slots for numof_elements: the smallest power of two keeping the load <= 7/8
        EDERA_STATIC_CONSTEXPR size_t capacity_for(size_t numof_elements){
            EDERA_MEM_ASSERT(numof_elements <= max_capacity / 8 * 7);   //keys are uint32_t
            size_t capacity = min_capacity;
            while(capacity / 8 * 7 < numof_elements)
                capacity *= 2;
            return capacity;
        }//()


        //bytes of a table with capacity slots: keys + values
        template <typename T>
        EDERA_STATIC_CONSTEXPR size_t bytes_for(size_t capacity){
            return capacity * (sizeof(uint32_t) + sizeof(T));
        }//()


        EDERA_STATIC_INLINE bool valid_capacity(size_t capacity){
            return capacity >= min_capacity && capacity <= max_capacity && (capacity & (capacity - 1)) == 0;
        }//()


        //a buffer seen as keys + values
        template <typename T>
        struct view
        {
            uint32_t *keys;
            T        *values;
            size_t    mask;      //capacity - 1

            view(void *data, size_t capacity)
                :keys  {static_cast<uint32_t *>(data)}
                ,values{reinterpret_cast<T *>(static_cast<uint32_t *>(data) + capacity)}
                ,mask  {capacity - 1}
            {}//()

            EDERA_INLINE size_t capacity()const{ return mask + 1; }

            //home slot of a key: its low bits
            EDERA_INLINE size_t home(uint32_t key)const{
                return size_t(key) & mask;
            }//()

            //how far slot i is from the home of the key it holds
            EDERA_INLINE size_t dist(uint32_t key, size_t i)const{
                return (i - home(key)) & mask;
            }//()

            EDERA_INLINE T* value(size_t i)const{
                return std::launder(values + i);
            }//()
        };//[]




        //all slots empty: for raw memory just reserved
        template <typename T>
        EDERA_STATIC_INLINE void init(const view<T> &v){
            std::memset(v.keys, 0, v.capacity() * sizeof(uint32_t));
        }//()


        //slot holding key, or v.capacity() if there is none
        template <typename T>
        EDERA_STATIC_INLINE size_t find(const view<T> &v, uint32_t key){
            if(key == 0)
                return v.capacity();
            size_t h = v.home(key);
            uint32_t k = v.keys[h];
            if(k == key)                          //at its home slot
                return h;
            for(size_t d = 1; k != 0; ++d){
                h = (h + 1) & v.mask;
                k = v.keys[h];
                if(k == key)
                    return h;
                if(v.dist(k, h) < d)             //a home past ours: the key is not in the table
                    break;
            }//-
            return v.capacity();
        }//()


        //builds T(args...) for a new key and returns it; nullptr if the key is already there
        //(nothing is built, the old value is kept). A new key in a full table aborts.
        template <typename T, typename... ARGS>
        static T* emplace(const view<T> &v, size_t &size, uint32_t key, ARGS &&...args){
            EDERA_MEM_ASSERT(key != 0);            //0 is the empty-slot key
            return _emplace_key(v, size, key, std::forward<ARGS>(args)...);
        }//()


        //destroys the element with key; false if there is none
        template <typename T>
        static bool remove(const view<T> &v, size_t &size, uint32_t key){
            const size_t i = find(v, key);
            if(i == v.capacity())
                return false;
            v.value(i)->~T();
            v.keys[i] = 0;
            --size;
            _shift_left(v, i);
            return true;
        }//()


        //destroys every element, all slots empty
        template <typename T>
        static void clear(const view<T> &v, size_t &size){
            if(size == 0)
                return;
            if constexpr (!std::is_trivially_destructible<T>::value){
                for(size_t i = 0; i <= v.mask; ++i){
                    if(v.keys[i] != 0)
                        v.value(i)->~T();
                }//-
            }//-
            init(v);
            size = 0;
        }//()


        //moves every element of src into the empty table dst (another capacity), destroying them in src
        template <typename T>
        static void move_all(const view<T> &dst, size_t &dst_size, const view<T> &src, size_t &src_size){
            EDERA_MEM_ASSERT(dst.capacity() >= src_size);
            for(size_t i = 0; i <= src.mask; ++i){
                if(src.keys[i] != 0){
                    _emplace_key(dst, dst_size, src.keys[i], std::move(*src.value(i)));
                    src.value(i)->~T();
                    src.keys[i] = 0;
                }//-
            }//-
            src_size = 0;
        }//()


        //copies the elements of src into the empty table dst with the same capacity (same slots)
        template <typename T>
        static void copy_all(const view<T> &dst, size_t &dst_size, const view<T> &src){
            for(size_t i = 0; i <= src.mask; ++i){
                if(src.keys[i] != 0){
                    ::new(static_cast<void *>(dst.values + i)) T(*src.value(i));
                    dst.keys[i] = src.keys[i];     //live only once built: on a throw the owner destroys what was built
                    ++dst_size;
                }//-
            }//-
        }//()



    private:
        template <typename T, typename... ARGS>
        static T* _emplace_key(const view<T> &v, size_t &size, uint32_t key, ARGS &&...args){
            size_t h = v.home(key);
            size_t d = 0;
            for(; d <= v.mask; ++d){
                const uint32_t k = v.keys[h];
                if(k == key)
                    return nullptr;
                if(k == 0 || v.dist(k, h) < d)    //our place: the cluster stays sorted by home
                    break;
                h = (h + 1) & v.mask;
            }//-
            EDERA_MEM_ASSERT(size < v.capacity());   //a new key needs a free slot

            if(v.keys[h] != 0)
                _shift_right(v, h);                //free slot h, the rest of the cluster one step on

            //slot h is free: build, marked live only once built
            hole_guard<T> guard{v, h, false};      //a throwing ctor closes the hole again
            T *obj = ::new(static_cast<void *>(v.values + h)) T(std::forward<ARGS>(args)...);
            guard.committed = true;
            v.keys[h] = key;
            ++size;
            return obj;
        }//()


        //moves the element of slot from into the free slot to
        template <typename T>
        EDERA_STATIC_INLINE void _move_slot(const view<T> &v, size_t to, size_t from){
            ::new(static_cast<void *>(v.values + to)) T(std::move(*v.value(from)));
            v.value(from)->~T();
            v.keys[to]   = v.keys[from];
            v.keys[from] = 0;
        }//()

        //slot i is taken: moves i and the rest of its cluster one slot on, slot i ends free
        template <typename T>
        static void _shift_right(const view<T> &v, size_t i){
            size_t e = i;
            while(v.keys[e] != 0)                  //first free slot after i (the table is not full)
                e = (e + 1) & v.mask;
            while(e != i){
                const size_t prev = (e - 1) & v.mask;
                _move_slot(v, e, prev);
                e = prev;
            }//-
        }//()

        //slot i was emptied: pulls back the following elements that are not in their home
        template <typename T>
        static void _shift_left(const view<T> &v, size_t i){
            size_t next = (i + 1) & v.mask;
            while(v.keys[next] != 0 && v.dist(v.keys[next], next) != 0){
                _move_slot(v, i, next);
                i    = next;
                next = (next + 1) & v.mask;
            }//-
        }//()

        //closes the hole opened by emplace() if the constructor of T throws
        template <typename T>
        struct hole_guard
        {
            const view<T> &v;
            size_t         slot;
            bool           committed;
            ~hole_guard(){
                if(!committed)
                    _shift_left(v, slot);
            }//()
        };//[]
    };//[]


}//{}

#endif //EDERA_HSTABLE_CORE_H
