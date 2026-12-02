//
// Created by Fabio Gagliardi on 13/11/18.
//

#ifndef EDERA_HOOKS_HSTABLE_H
#define EDERA_HOOKS_HSTABLE_H

#include <utility>

#include "edera/allocators/hooks_allocator.h"
#include "edera/hash_table/hstable_core.h"

namespace edera{


    //=====================================================================================
    //  hooks_hstable<T>: a handle to a hash table stored in a hooks_allocator node
    //
    //  KEYS: uint32_t hashes, 0 reserved; a const char* key is hashed with hash_sdbm
    //        (see hstable_core.h: two strings with the same hash are the same key)
    //
    //  OWNERSHIP
    //  - the node and its memory belong to the hooks_allocator, not to the hooks_hstable
    //  - more hooks_hstables can hook the same node (copy, initialize_from_index/_signature):
    //    they all see the same elements
    //  - the destructor destroys nothing: elements are destroyed only by clear(), remove(),
    //    expand() (it moves them) and a new reserve()
    //  - for a T with a destructor, call clear() before the allocator removes the node
    //  - use the node only through hooks_hstable: node::expand()/allocate() break the table
    //
    //  NULL HANDLE
    //  - a hooks_hstable is null until reserve() or initialize_from_index/_signature()
    //  - initialize_from_signature() leaves it null when no node has that signature:
    //    check valid() before using it (only clear() and valid() accept a null handle)
    //
    //  CAPACITY
    //  - reserve(n): capacity() = slots, the smallest power of two keeping n elements at
    //    load <= 7/8; a new key in a full table aborts (check full())
    //  - growth is explicit: expand(n) rehashes into room for n more elements; pointers
    //    taken before are invalidated, also those of the other handles on the same node
    //  - insert() of a key already there returns nullptr and keeps the old value
    //  - pointers from find()/insert() stay valid until the next insert(), remove() or
    //    clear() (insert and remove move the elements of a cluster)
    //
    //  THREAD SAFETY
    //  - not thread-safe: handles on the same node used by different threads need an
    //    external lock
    //  - the first reserve() of different hooks_hstables can run in parallel on the same
    //    allocator, also with initialize_from_index/_signature() on other threads; a handle
    //    found that way may not be used before that reserve() has returned (synchronize)
    //  - a second reserve() changes the node signature: no lookup may run meanwhile
    //=====================================================================================
    template <typename T>
    class hooks_hstable
    {
        //the node buffer is aligned to the cache line
        static_assert(alignof(T) <= EDERA_CACHE_LINE_SIZE, "hooks_hstable: alignof(T) must be <= EDERA_CACHE_LINE_SIZE");

        //a node slot = one key + one value: node capacity == table capacity
        EDERA_STATIC_CONSTEXPR size_t slot_bytes = sizeof(uint32_t) + sizeof(T);

        using view = hstable_core::view<T>;

    public:
        //===============
        //----DEFAULT
        //===============
        hooks_hstable() = default;

        //----handle: the destructor leaves the elements in the node (see OWNERSHIP)
        ~hooks_hstable() = default;

        //----COPY: copies the handle, both hook the same node
        hooks_hstable(const hooks_hstable &) = default;
        hooks_hstable& operator =(const hooks_hstable &) = default;




        //===========================
        //----ALLOCATE RAW MEMORY
        //===========================
        void reserve(hooks_allocator &_allocator, size_t numof_elements, uint32_t signature){
            const size_t n = hstable_core::capacity_for(numof_elements);
            if(m_ptr_node != nullptr){
                //already reserved: destroy the elements and reuse the same node (new signature: not thread-safe)
                clear();
                m_ptr_node->reserve(hooks_allocator::node::id_t(signature, m_ptr_node->get_id().index), n, slot_bytes);
            }else{
                m_ptr_node = _allocator.allocate(signature);   //id set under the allocator lock
                m_ptr_node->reserve(n, slot_bytes);
            }//-
            hstable_core::init(_view());
        }//()


        void initialize_from_index(hooks_allocator &_allocator, size_t index){
            if(m_ptr_node == nullptr)
                m_ptr_node = _allocator.get_node(index);
        }//()

        void initialize_from_signature(hooks_allocator &_allocator, uint32_t signature){
            if(m_ptr_node == nullptr)
                m_ptr_node = _allocator.find_node(signature);
        }//()




        //====================
        //----RESIZE TABLE
        //====================
        //rehashes every element into room for numof_elements more
        void expand(size_t numof_elements){
            hooks_allocator::node *_node = m_ptr_node;
            const size_t old_capacity = _node->capacity();
            const size_t new_capacity = hstable_core::capacity_for(mem::checked_add(old_capacity / 8 * 7, numof_elements));

            //the node frees its memory in reserve(): park the elements in a temporary table
            const view tmp{mem::allocate_align(hstable_core::bytes_for<T>(old_capacity), EDERA_CACHE_LINE_SIZE), old_capacity};
            size_t tmp_size  = 0;
            size_t node_size = _node->size();
            hstable_core::init(tmp);
            hstable_core::move_all(tmp, tmp_size, _view(), node_size);

            _node->reserve(new_capacity, slot_bytes);   //memory only, the id is kept
            hstable_core::init(_view());
            size_t new_size = 0;
            hstable_core::move_all(_view(), new_size, tmp, tmp_size);
            _node->set_allocations(new_size);

            mem::deallocate_align(tmp.keys);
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
            if(m_ptr_node == nullptr)   //never reserved: nothing to destroy
                return;
            size_t n = m_ptr_node->size();
            hstable_core::clear(_view(), n);
            m_ptr_node->clear();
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
        //false until the handle hooks a node (see NULL HANDLE)
        bool   valid()const   { return m_ptr_node != nullptr; }
        size_t size()const    { return m_ptr_node->size(); }
        size_t capacity()const{ return m_ptr_node->capacity(); }
        bool   empty()const   { return m_ptr_node->empty(); }
        bool   full()const    { return m_ptr_node->full(); }




    private:
        view _view()const{
            return view{const_cast<void *>(static_cast<const hooks_allocator::node *>(m_ptr_node)->data()), m_ptr_node->capacity()};
        }//()

        template <typename... ARGS>
        T* _emplace(uint32_t key, ARGS &&...args){
            size_t n = m_ptr_node->size();
            T *obj = hstable_core::emplace(_view(), n, key, std::forward<ARGS>(args)...);
            m_ptr_node->set_allocations(n);
            return obj;
        }//()

        bool _remove(uint32_t key){
            size_t n = m_ptr_node->size();
            const bool removed = hstable_core::remove(_view(), n, key);
            m_ptr_node->set_allocations(n);
            return removed;
        }//()

        T* _find(uint32_t key)const{
            const view v = _view();
            const size_t i = hstable_core::find(v, key);
            return i == v.capacity() ? nullptr : v.value(i);
        }//()

    private:
        hooks_allocator::node *m_ptr_node = nullptr;
    };//[]


}//{}

#endif //EDERA_HOOKS_HSTABLE_H
