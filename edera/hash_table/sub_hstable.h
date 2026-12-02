//
// Created by Fabio Gagliardi on 08/09/18.
//

#ifndef EDERA_SUB_HSTABLE_H
#define EDERA_SUB_HSTABLE_H

#include <utility>

#include "edera/allocators/blocks_allocator.h"
#include "edera/hash_table/hstable_core.h"
#include "edera/memory/relocatable.h"

namespace edera{


    //=====================================================================================
    //  sub_hstable: hash table in a block of a shared blocks_allocator
    //
    //  one blocks_allocator buffer holds many block containers (sub_array, sub_hstable),
    //  each of its own type: a sub_hstable is the typed sub-region of that buffer.
    //  It holds a handle to its block (allocator + offset), not the memory itself.
    //
    //  KEYS: uint32_t hashes, 0 reserved; a const char* key is hashed with hash_sdbm
    //        (see hstable_core.h: two strings with the same hash are the same key)
    //
    //  OWNERSHIP
    //  the memory belongs to the blocks_allocator, which must outlive the table.
    //  sub_hstable owns only the lifetime of its elements: it destroys them in clear(),
    //  reserve(), set_block(), move assignment and its destructor; it never frees memory.
    //
    //  BLOCK HANDLING
    //  - reserve(n): new empty block with room for n elements (capacity() = slots, the
    //    smallest power of two keeping n elements at load <= 7/8)
    //  - get_block()/set_block() hand a block over between sub_hstables of the same T:
    //    set_block() accepts only a block built by a sub_hstable<T> (its keys are
    //    initialized). Two tables must never hold the same block with live elements.
    //  - no copy (it would share the block); move is O(1), the source is left empty
    //
    //  CAPACITY
    //  - fixed by the block: a new key in a full table aborts (check full())
    //  - insert() of a key already there returns nullptr and keeps the old value
    //  - pointers from find()/insert() stay valid until the next insert(), remove() or
    //    clear() (insert and remove move the elements of a cluster)
    //
    //  ALLOCATOR EXPAND
    //  - blocks_allocator::expand() keeps the block valid (it stores an offset), but it
    //    moves the buffer: pointers taken before are invalidated
    //  - expand() moves the elements with a byte copy (memcpy): T must be trivially
    //    relocatable, checked at compile time (see edera/memory/relocatable.h)
    //
    //  SIZING THE ALLOCATOR
    //  reserve the sum of blocks_allocator::aligned_size(calculate_table_size(n)).
    //
    //  THREAD SAFETY
    //  - different sub_hstables (different blocks) can be used by different threads at once
    //  - a single sub_hstable is not thread-safe: protect it with an external lock
    //  - if another thread may call reserve()/expand() on the allocator, hold
    //    allocator.shared_access() around the work on the elements (see blocks_allocator)
    //=====================================================================================
    template <typename T>
    class sub_hstable
    {
        //blocks_allocator::expand() moves the elements with memcpy: see edera/memory/relocatable.h
        static_assert(is_trivially_relocatable<T>::value, "sub_hstable: T must be trivially relocatable (specialize edera::is_trivially_relocatable)");

        //blocks_allocator aligns blocks at most to the cache line (its buffer start)
        static_assert(alignof(T) <= EDERA_CACHE_LINE_SIZE, "sub_hstable: alignof(T) must be <= EDERA_CACHE_LINE_SIZE");

        EDERA_STATIC_CONSTEXPR size_t block_alignment = alignof(T) > EDERA_BLOCK_ALIGNMENT ? alignof(T) : EDERA_BLOCK_ALIGNMENT;

        EDERA_STATIC_CONSTEXPR size_t slot_bytes = sizeof(uint32_t) + sizeof(T);

        using view = hstable_core::view<T>;

    public:

        //bytes needed by a table for numof_elements: pass it to blocks_allocator::aligned_size()
        EDERA_STATIC_CONSTEXPR size_t calculate_table_size(size_t numof_elements){
            size_t bytes = 0;
            EDERA_MEM_ASSERT(!__builtin_mul_overflow(hstable_core::capacity_for(numof_elements), slot_bytes, &bytes));   //size overflow
            return bytes;
        }//()



    public:
        //===============
        //----DEFAULT
        //===============
        sub_hstable() = default;

        ~sub_hstable(){
            clear();
        }//()



        //====================
        //----CONSTRUCTORS
        //====================
        //no copy: two tables would own the same block and destroy its elements twice
        sub_hstable(const sub_hstable &) = delete;
        sub_hstable &operator=(const sub_hstable &) = delete;

        //move: O(1), takes the block; the source is left empty, with no block
        sub_hstable(sub_hstable &&other)noexcept
            :m_block{other.m_block}
        {
            other.m_block = blocks_allocator::block_info{};
        }//()

        sub_hstable &operator=(sub_hstable &&other)noexcept{
            if(this != &other){
                clear();                          //destroy the elements of the old block
                m_block       = other.m_block;
                other.m_block = blocks_allocator::block_info{};
            }//-
            return *this;
        }//()

        explicit sub_hstable(const blocks_allocator::block_info &block)
            :m_block{block}
        {_check_block();}//()




        //=========================
        //----INITIALIZE TABLE
        //=========================
        blocks_allocator::block_info reserve(blocks_allocator &allocator, size_t numof_elements){
            clear();                              //destroy the elements of the old block
            m_block = allocator.allocate_block(calculate_table_size(numof_elements), block_alignment);
            hstable_core::init(_view());
            return m_block;
        }//()




        //========================
        //----BLOCK
        //========================
        void set_block(const blocks_allocator::block_info &block){
            clear();                              //destroy the elements of the old block
            m_block = block;
            _check_block();
        }//()

        blocks_allocator::block_info get_block()const{
            return m_block;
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

        void clear(){
            if(!m_block.is_empty())
                hstable_core::clear(_view(), m_block.allocs);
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




        //============
        //----INFO
        //============
        size_t capacity()const     { return m_block.capacity / slot_bytes; }
        size_t capacity_byte()const{ return m_block.capacity; }
        size_t size()const         { return m_block.allocs; }
        bool   empty()const        { return m_block.allocs == 0; }
        bool   full()const         { return m_block.allocs == capacity(); }




    private:
        //a block given from outside must be a sub_hstable<T> block
        void _check_block()const{
            if(m_block.is_empty())
                return;
            EDERA_MEM_ASSERT(reinterpret_cast<uintptr_t>(m_block.data()) % alignof(T) == 0);
            EDERA_MEM_ASSERT(m_block.capacity % slot_bytes == 0);
            EDERA_MEM_ASSERT(hstable_core::valid_capacity(capacity()));
            EDERA_MEM_ASSERT(m_block.allocs <= capacity());
        }//()

        view _view()const{
            return view{const_cast<void *>(m_block.data()), capacity()};   //const tables only read through it
        }//()

        template <typename... ARGS>
        T* _emplace(uint32_t key, ARGS &&...args){
            EDERA_MEM_ASSERT(!m_block.is_empty());   //reserve the table first
            return hstable_core::emplace(_view(), m_block.allocs, key, std::forward<ARGS>(args)...);
        }//()

        bool _remove(uint32_t key){
            return m_block.is_empty() ? false : hstable_core::remove(_view(), m_block.allocs, key);
        }//()

        T* _find(uint32_t key)const{
            if(m_block.is_empty())
                return nullptr;
            const view v = _view();
            const size_t i = hstable_core::find(v, key);
            return i == v.capacity() ? nullptr : v.value(i);
        }//()

    private:
        blocks_allocator::block_info m_block{};
    };//[]


}//{}

#endif //EDERA_SUB_HSTABLE_H
