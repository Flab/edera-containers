//
// Created by Fabio Gagliardi on 07/09/18.
//

#ifndef EDERA_FIX_QUEUE_H
#define EDERA_FIX_QUEUE_H

#include <new>
#include <type_traits>
#include <utility>

#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"

namespace edera{

    //=====================================================================================
    //  xqueue: FIFO of up to N elements of T in a fixed ring buffer inside the object
    //
    //  LIFETIME
    //  the buffer is raw memory: only live elements are constructed/destroyed,
    //  T needs no default constructor.
    //
    //  CAPACITY
    //  - ring buffer: pop() frees a slot that the next push() reuses, no allocation ever
    //  - push()/emplace() on a full queue abort (check full())
    //  - front()/back() on an empty queue abort; pop() on an empty queue does nothing
    //
    //  SIZE AND MOVE
    //  - sizeof(xqueue) ~ N * sizeof(T): a large N as a local variable can overflow the stack
    //  - move and copy are O(n): every element is moved/copied one by one
    //
    //  THREAD SAFETY: not thread-safe. Protect a shared xqueue with an external lock.
    //=====================================================================================
    template <typename T, size_t N>
    class xqueue
    {
        static_assert(N > 0, "xqueue: N must be greater than 0");

    public:
        //===============
        //----DEFAULT
        //===============
        xqueue() = default;

        ~xqueue(){
            _clear();
        }//()



        //====================
        //----CONSTRUCTORS
        //====================
        xqueue(const xqueue &_q)
            :xqueue()   //delegating: if a copy throws, the destructor cleans up what was built
        {
            for(size_t i = 0; i < _q.m_size; ++i)
                _emplace(_q._at(i));
        }//()

        xqueue(xqueue &&_q)noexcept(std::is_nothrow_move_constructible<T>::value)
            :xqueue()
        {
            for(size_t i = 0; i < _q.m_size; ++i)
                _emplace(std::move(_q._at(i)));
            _q._clear();
        }//()



        //========================
        //----ASSIGN OPERATORS
        //========================
        xqueue& operator =(const xqueue &_q){
            if(this != &_q){
                _clear();
                for(size_t i = 0; i < _q.m_size; ++i)
                    _emplace(_q._at(i));
            }//-
            return *this;
        }//()

        xqueue& operator =(xqueue &&_q)noexcept(std::is_nothrow_move_constructible<T>::value){
            if(this != &_q){
                _clear();
                for(size_t i = 0; i < _q.m_size; ++i)
                    _emplace(std::move(_q._at(i)));
                _q._clear();
            }//-
            return *this;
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

        void pop(){
            if(m_size == 0)
                return;
            _at(0).~T();
            m_head = (m_head + 1 == N) ? 0 : m_head + 1;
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



        //=============
        //----INFO
        //=============
        size_t size()const{
            return m_size;
        }//()
        static constexpr size_t capacity(){
            return N;
        }//()
        bool empty()const{
            return m_size == 0;
        }//()
        bool full()const{
            return m_size == N;
        }//()



    private:
        //i-th element from the front (i < m_size)
        T& _at(size_t i){
            size_t slot = m_head + i;
            if(slot >= N)
                slot -= N;
            return *std::launder(reinterpret_cast<T*>(m_storage + slot * sizeof(T)));
        }//()
        const T& _at(size_t i)const{
            return const_cast<xqueue*>(this)->_at(i);
        }//()

        //builds one element at the back: it is counted only if the construction succeeds
        template <typename... ARGS>
        T* _emplace(ARGS &&...args){
            EDERA_MEM_ASSERT(m_size < N);
            size_t slot = m_head + m_size;
            if(slot >= N)
                slot -= N;
            void *_slot = m_storage + slot * sizeof(T);
            T *_obj = nullptr;
            if constexpr (std::is_constructible<T, ARGS...>::value)
                _obj = ::new(_slot) T(std::forward<ARGS>(args)...);
            else
                _obj = ::new(_slot) T{std::forward<ARGS>(args)...};   //aggregates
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


    private:
        alignas(T) unsigned char m_storage[N * sizeof(T)];
        size_t m_head = 0;   //slot of the front element
        size_t m_size = 0;
    };//[]


}//{}


#endif //EDERA_FIX_QUEUE_H
