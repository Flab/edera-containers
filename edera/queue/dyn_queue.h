//
// Created by Fabio Gagliardi on 07/09/18.
//

#ifndef EDERA_DYN_QUEUE_H
#define EDERA_DYN_QUEUE_H

#include <new>
#include <type_traits>
#include <utility>

#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"

namespace edera{

    //=====================================================================================
    //  dqueue: FIFO of T in a heap ring buffer
    //
    //  CAPACITY (same rules as darray)
    //  - reserve(n) first: push()/emplace() never allocate, on a full queue they abort
    //  - ring buffer: pop() frees a slot that the next push() reuses
    //  - growth is always explicit: expand(n), or push_expand()/emplace_expand() (x2)
    //  - front()/back() on an empty queue abort; pop() on an empty queue does nothing
    //
    //  INVALIDATION
    //  - reserve() destroys every element and restarts from scratch
    //  - expand() keeps the elements but moves them: references taken before are invalidated
    //
    //  COPY AND MOVE: copy is element by element (same capacity), move is O(1)
    //
    //  THREAD SAFETY: not thread-safe. Protect a shared dqueue with an external lock.
    //=====================================================================================
    template <typename T, size_t ALIGNMENT = alignof(T)>
    class dqueue
    {
        static_assert(ALIGNMENT > 0 && (ALIGNMENT & (ALIGNMENT - 1)) == 0, "dqueue: ALIGNMENT must be a power of 2");
        static_assert(ALIGNMENT >= alignof(T),                             "dqueue: ALIGNMENT must be at least alignof(T)");

    public:
        //===============
        //----DEFAULT
        //===============
        dqueue() = default;

        explicit dqueue(size_t numof_elements){
            reserve(numof_elements);
        }//()

        ~dqueue(){
            _release();
        }//()



        //====================
        //----CONSTRUCTORS
        //====================
        dqueue(const dqueue &_q)
            :dqueue()   //delegating: if a copy throws, the destructor cleans up what was built
        {
            _copy_from(_q);
        }//()

        dqueue(dqueue &&_q)noexcept
            :m_data{_q.m_data}, m_capacity{_q.m_capacity}, m_head{_q.m_head}, m_size{_q.m_size}
        {
            _q._forget();
        }//()



        //========================
        //----ASSIGN OPERATORS
        //========================
        dqueue& operator =(const dqueue &_q){
            if(this != &_q){
                _release();
                _copy_from(_q);
            }//-
            return *this;
        }//()

        dqueue& operator =(dqueue &&_q)noexcept{
            if(this != &_q){
                _release();
                m_data     = _q.m_data;
                m_capacity = _q.m_capacity;
                m_head     = _q.m_head;
                m_size     = _q.m_size;
                _q._forget();
            }//-
            return *this;
        }//()



        //===========================
        //----ALLOCATE RAW MEMORY
        //===========================
        //restarts from scratch: destroys every element (use expand() to keep them)
        void reserve(size_t size){
            EDERA_MEM_ASSERT(size > 0);
            _release();
            m_data     = static_cast<T*>(mem::allocate_align(mem::checked_mul(size, sizeof(T)), ALIGNMENT));
            m_capacity = size;
        }//()

        //adds size slots, keeping the elements (moved, in order, to a new buffer)
        void expand(size_t size){
            EDERA_MEM_ASSERT(size > 0);
            dqueue grown;
            grown.reserve(mem::checked_add(m_capacity, size));
            for(size_t i = 0; i < m_size; ++i)
                grown._emplace(std::move_if_noexcept(_at(i)));
            *this = std::move(grown);
        }//()



        //=======================
        //----INSERT & REMOVE
        //=======================
        void push(const T &_o){
            _emplace(_o);
        }//()
        void push(T &&_o){
            _emplace(std::move(_o));
        }//()

        template <typename... ARGS>
        T& emplace(ARGS &&...args){
            return *_emplace(std::forward<ARGS>(args)...);
        }//()

        //like push()/emplace(), but a full queue grows (x2, or 1 if empty)
        void push_expand(const T &_o){
            emplace_expand(_o);
        }//()
        void push_expand(T &&_o){
            emplace_expand(std::move(_o));
        }//()

        template <typename... ARGS>
        T& emplace_expand(ARGS &&...args){
            if(full()){
                T value = _make(std::forward<ARGS>(args)...);   //build first: args may refer to elements of this queue
                expand(m_capacity == 0 ? 1 : m_capacity);
                return *_emplace(std::move(value));
            }//-
            return *_emplace(std::forward<ARGS>(args)...);
        }//()

        void pop(){
            if(m_size == 0)
                return;
            _at(0).~T();
            m_head = (m_head + 1 == m_capacity) ? 0 : m_head + 1;
            --m_size;
            if(m_size == 0)
                m_head = 0;
        }//()

        void clear(){
            _clear();
        }//()



        //================
        //----GET DATA
        //================
        const T& front()const{
            EDERA_MEM_ASSERT(m_size > 0);
            return _at(0);
        }//()
        T& front(){
            EDERA_MEM_ASSERT(m_size > 0);
            return _at(0);
        }//()

        const T& back()const{
            EDERA_MEM_ASSERT(m_size > 0);
            return _at(m_size - 1);
        }//()
        T& back(){
            EDERA_MEM_ASSERT(m_size > 0);
            return _at(m_size - 1);
        }//()



        //============
        //----INFO
        //============
        size_t size()const{
            return m_size;
        }//()
        size_t capacity()const{
            return m_capacity;
        }//()
        bool empty()const{
            return m_size == 0;
        }//()
        bool full()const{
            return m_size == m_capacity;   //also true for a queue never reserved
        }//()



    private:
        //i-th element from the front (i < m_size)
        T& _at(size_t i){
            size_t slot = m_head + i;
            if(slot >= m_capacity)
                slot -= m_capacity;
            return m_data[slot];
        }//()
        const T& _at(size_t i)const{
            return const_cast<dqueue*>(this)->_at(i);
        }//()

        template <typename... ARGS>
        static T _make(ARGS &&...args){
            if constexpr (std::is_constructible<T, ARGS...>::value)
                return T(std::forward<ARGS>(args)...);
            else
                return T{std::forward<ARGS>(args)...};
        }//()

        //builds one element at the back: it is counted only if the construction succeeds
        template <typename... ARGS>
        T* _emplace(ARGS &&...args){
            EDERA_MEM_ASSERT(m_size < m_capacity);
            size_t slot = m_head + m_size;
            if(slot >= m_capacity)
                slot -= m_capacity;
            T *_obj = nullptr;
            if constexpr (std::is_constructible<T, ARGS...>::value)
                _obj = ::new(static_cast<void*>(m_data + slot)) T(std::forward<ARGS>(args)...);
            else
                _obj = ::new(static_cast<void*>(m_data + slot)) T{std::forward<ARGS>(args)...};   //aggregates
            ++m_size;
            return _obj;
        }//()

        void _clear(){
            if constexpr (!std::is_trivially_destructible<T>::value){
                for(size_t i = 0; i < m_size; ++i)
                    _at(i).~T();
            }//-
            m_head = 0;
            m_size = 0;
        }//()

        //destroys the elements and frees the buffer
        void _release(){
            _clear();
            if(m_data)
                mem::deallocate_align(m_data);
            _forget();
        }//()

        void _forget(){
            m_data     = nullptr;
            m_capacity = 0;
            m_head     = 0;
            m_size     = 0;
        }//()

        //this is empty and unallocated: same capacity as the source, elements copied in order
        void _copy_from(const dqueue &_q){
            if(_q.m_capacity == 0)
                return;
            reserve(_q.m_capacity);
            for(size_t i = 0; i < _q.m_size; ++i)
                _emplace(_q._at(i));
        }//()


    private:
        T      *m_data     = nullptr;
        size_t  m_capacity = 0;
        size_t  m_head     = 0;   //slot of the front element
        size_t  m_size     = 0;
    };//[]

}//{}

#endif //EDERA_DYN_QUEUE_H
