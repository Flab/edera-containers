//
// Created by Fabio Gagliardi on 12/11/18.
//

#ifndef EDERA_HOOKS_ARRAY_H
#define EDERA_HOOKS_ARRAY_H

#include <type_traits>
#include <utility>

#include "edera/allocators/hooks_allocator.h"
#include "edera/memory/relocatable.h"

namespace edera{


    //=====================================================================================
    //  hooks_array<T>: a handle to an array stored in a hooks_allocator node
    //
    //  OWNERSHIP
    //  - the node and its memory belong to the hooks_allocator, not to the hooks_array
    //  - more hooks_arrays can hook the same node (copy, initialize_from_index/_signature):
    //    they all see the same elements
    //  - the destructor destroys nothing: elements are destroyed only by clear(), pop()
    //    and a new reserve()
    //  - for a T with a destructor, call clear() before the allocator removes the node
    //
    //  NULL HANDLE
    //  - a hooks_array is null until reserve() or initialize_from_index/_signature()
    //  - initialize_from_signature() leaves it null when no node has that signature:
    //    check valid() before using it (only clear() and valid() accept a null handle)
    //
    //  EXPAND
    //  - expand() moves the buffer: pointers, references and iterators taken before are
    //    invalidated, also those of the other handles on the same node
    //
    //  THREAD SAFETY
    //  - not thread-safe: handles on the same node used by different threads need an
    //    external lock
    //  - the first reserve() of different hooks_arrays can run in parallel on the same
    //    allocator, also with initialize_from_index/_signature() on other threads
    //  - a second reserve() changes the node signature: no lookup may run meanwhile
    //=====================================================================================
    template <typename T>
    class hooks_array
    {
        //node::expand() moves the elements with memcpy: see edera/memory/relocatable.h
        static_assert(is_trivially_relocatable<T>::value, "hooks_array: T must be trivially relocatable (specialize edera::is_trivially_relocatable)");

        //the node buffer is aligned to the cache line
        static_assert(alignof(T) <= EDERA_CACHE_LINE_SIZE, "hooks_array: alignof(T) must be <= EDERA_CACHE_LINE_SIZE");

    public:

        //contiguous elements: a pointer is a full random access iterator (std algorithms, range-for)
        using iterator       = T*;
        using const_iterator = const T*;


    public:
        //===============
        //----DEFAULT
        //===============
        hooks_array()
            :m_ptr_node{nullptr}
        {}//()

        //----handle: the destructor leaves the elements in the node (see OWNERSHIP)
        ~hooks_array() = default;

        //----COPY: copies the handle, both hook the same node
        hooks_array(const hooks_array &) = default;
        hooks_array& operator =(const hooks_array &) = default;




        //===========================
        //----ALLOCATE RAW MEMORY
        //===========================
        void reserve(hooks_allocator &_allocator, size_t numof_elements, uint32_t signature){
            if(m_ptr_node != nullptr){
                //already reserved: destroy the elements and reuse the same node (new signature: not thread-safe)
                _clear();
                m_ptr_node->reserve(hooks_allocator::node::id_t(signature, m_ptr_node->get_id().index), numof_elements, sizeof(T));
            }else{
                m_ptr_node = _allocator.allocate(signature);   //id set under the allocator lock
                m_ptr_node->reserve(numof_elements, sizeof(T));
            }//-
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
        //----RESIZE ARRAY
        //====================
        EDERA_CONSTEXPR void expand(size_t numof_elements)
            EDERA_ERROR_IF(numof_elements == 0, "dynamic array size must be greater than 0")
        {
            m_ptr_node->expand(numof_elements);
        }//()




        //=================
        //----PUSH DATA
        //=================
        EDERA_CONSTEXPR void push(const T &_value){
            _emplace(_value);
        }//()
        EDERA_CONSTEXPR void push(T &&_value){
            _emplace(std::move(_value));
        }//()

        //builds the element in place from the constructor arguments
        template<typename... ARGS>
        EDERA_CONSTEXPR T& emplace(ARGS &&...args){
            return *_emplace(std::forward<ARGS>(args)...);
        }//()


        EDERA_CONSTEXPR void pop(){
            if(!m_ptr_node->empty()){
                (data() + (size() - 1))->~T();   //last element
                m_ptr_node->deallocate();
            }//-
        }//()




        //=====================
        //----ALLOCATE DATA
        //=====================
        //value-initialized element: zero for trivial types
        EDERA_CONSTEXPR iterator insert(){
            return _emplace();
        }//()




        //==================
        //----CLEAR DATA
        //==================
        EDERA_CONSTEXPR void clear(){
            _clear();
        }//()




        //================
        //----GET DATA
        //================
        EDERA_INLINE T* data(){
            return reinterpret_cast<T*>(m_ptr_node->data());
        }//()

        EDERA_INLINE const T* data()const{
            return reinterpret_cast<const T*>(m_ptr_node->data());
        }//()


        EDERA_INLINE iterator begin(){
            return data();
        }//()

        EDERA_INLINE iterator end(){
            return data() + size();
        }//()

        EDERA_INLINE const_iterator begin()const{
            return data();
        }//()

        EDERA_INLINE const_iterator end()const{
            return data() + size();
        }//()


        EDERA_INLINE const T& operator [](size_t index)const{
            const T *_data = data();             //keep before the check: loop performance
            EDERA_MEM_ASSERT(index < size());
            return _data[index];
        }//()

        EDERA_INLINE T& operator [](size_t index){
            T *_data = data();                   //keep before the check: loop performance
            EDERA_MEM_ASSERT(index < size());
            return _data[index];
        }//()




        //============
        //----INFO
        //============
        //false until the handle hooks a node (see NULL HANDLE)
        EDERA_CONSTEXPR bool valid()const{
            return m_ptr_node != nullptr;
        }//()

        EDERA_CONSTEXPR size_t size()const{
            return m_ptr_node->size();
        }//()

        EDERA_CONSTEXPR size_t capacity()const{
            return m_ptr_node->capacity();
        }//()


        EDERA_CONSTEXPR bool empty()const{
            return m_ptr_node->empty();
        }//()
        EDERA_CONSTEXPR bool full()const{
            return  m_ptr_node->full();
        }//()




        //============
        //----LOG
        //============
        EDERA_CONSTEXPR void log(){
            m_ptr_node->memory_log();
        }//()

        EDERA_CONSTEXPR void log(const char *_file){
            m_ptr_node->memory_log(_file);
        }//()




    private:

        //builds in the first free slot; counted only once built: a throwing ctor leaves size unchanged
        template<typename... ARGS>
        EDERA_CONSTEXPR T* _emplace(ARGS &&...args){
            hooks_allocator::node *_node = m_ptr_node;   //locals: the T constructor may alias the node fields
            const size_t n = _node->size();
            EDERA_MEM_ASSERT(n < _node->capacity());
            void *_slot = reinterpret_cast<T *>(_node->data()) + n;
            T *_ptr = nullptr;
            if constexpr (std::is_constructible<T, ARGS...>::value)
                _ptr = ::new(_slot) T(std::forward<ARGS>(args)...);   //parentheses: same meaning as std emplace
            else
                _ptr = ::new(_slot) T{std::forward<ARGS>(args)...};   //aggregates (struct vertex{x, y, z})
            _node->set_allocations(n + 1);   //store, no reload of the count
            return _ptr;
        }//()

        EDERA_CONSTEXPR void _clear(){
            if(m_ptr_node == nullptr)   //never reserved: nothing to destroy
                return;
            if(!std::is_trivially_destructible<T>::value){
                T *_ptr = data();
                const size_t n = size();
                for(size_t i = 0; i < n; ++i)
                    (_ptr + i)->~T();
            }//-
            m_ptr_node->clear();   //size back to 0
        }//()


    private:
        hooks_allocator::node *m_ptr_node;
    };//[]


}//[]

#endif//EDERA_HOOKS_ARRAY_H
