//
// Created by Fabio Gagliardi on 03/09/18.
//

#ifndef EDERA_FIX_ARRAY_H
#define EDERA_FIX_ARRAY_H

#include <new>
#include <type_traits>
#include <utility>

#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"

namespace edera{


    //=====================================================================================
    //  xarray: up to N elements of T in a fixed buffer inside the object (no allocation)
    //
    //  LIFETIME
    //  the buffer is raw memory: an element exists only between push/emplace and
    //  pop/clear/destruction. T needs no default constructor, and only the live elements
    //  are ever constructed or destroyed.
    //
    //  CAPACITY
    //  - N is fixed at compile time: push()/emplace() on a full array abort (check full())
    //  - operator[] is bounds checked also in Release
    //
    //  SIZE AND MOVE
    //  - the object holds all N elements: sizeof(xarray) ~ N * sizeof(T). A large N as a
    //    local variable can overflow the stack: make it static, a member, or use darray
    //  - move and copy are O(n): every element is moved/copied one by one
    //    (darray moves in O(1), it only hands over its buffer)
    //
    //  THREAD SAFETY: not thread-safe. Protect a shared xarray with an external lock.
    //=====================================================================================
    template <typename T, size_t N>
    class xarray
    {
        static_assert(N > 0, "xarray: N must be greater than 0");   //a zero-length array is not standard C++

    public:

        //contiguous elements: a pointer is a full random access iterator (std algorithms, range-for)
        using iterator       = T*;
        using const_iterator = const T*;



    public:
        //===============
        //----DEFAULT
        //===============
        xarray() = default;

        ~xarray(){
            _clear();
        }//()




        //====================
        //----CONSTRUCTORS
        //====================
        xarray(const xarray &_a)
        {
            _copy_from(_a);
        }//()

        xarray(xarray &&_a)noexcept(std::is_nothrow_move_constructible<T>::value)
        {
            _move_from(std::move(_a));
        }//()




        //========================
        //----ASSIGN OPERATORS
        //========================
        xarray& operator =(const xarray &_a)
        {
            if(this != &_a){
                _clear();   //destroy the current elements before copying
                _copy_from(_a);
            }//-
            return *this;
        }//()

        xarray& operator =(xarray &&_a)noexcept(std::is_nothrow_move_constructible<T>::value)
        {
            if(this != &_a){
                _clear();   //destroy the current elements before taking the new ones
                _move_from(std::move(_a));
            }//-
            return *this;
        }//()



        //=======================
        //----ALLOCATION INFO
        //=======================
        EDERA_CONSTEXPR size_t size()const{
            return m_size;
        }//()
        EDERA_CONSTEXPR size_t  capacity()const{
            return N;
        }//()

        EDERA_CONSTEXPR bool empty()const{
            return m_size == 0;
        }//()
        EDERA_CONSTEXPR bool full()const{
            return m_size == N;   //push()/emplace() on a full array abort: check this first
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

        //builds the element directly in the array from its constructor arguments: no temporary
        template <typename... ARGS>
        T& emplace(ARGS &&...args){
            return *_emplace(std::forward<ARGS>(args)...);
        }//()

        void pop(){
            if(m_size == 0)                        //empty: nothing to remove (same as darray)
                return;
            size_t end = m_size - 1;
            _data()[end].~T();
            m_size = end;
        }//()


        void clear(){
            _clear();
        }//()





        //================
        //----GET DATA
        //================
        T* data(){
            return _data();
        }//()
        const T* data()const{
            return _data();
        }//()


        const T& operator [](size_t index)const {
            EDERA_MEM_ASSERT(index < m_size);   //only live elements, also in Release
            return _data()[index];
        }//()

        T& operator [](size_t index) {
            EDERA_MEM_ASSERT(index < m_size);   //only live elements, also in Release
            return _data()[index];
        }//()




        //====================
        //----GET ITERATOR
        //====================
        iterator begin(){
            return _data();
        }//()
        iterator end(){
            return _data() + m_size;
        }//()

        const_iterator begin()const{
            return _data();
        }//()
        const_iterator end()const{
            return _data() + m_size;
        }//()





    private:
        //destroys the elements already built if a multi-element construction throws
        struct clear_guard
        {
            xarray &_array;
            bool    committed;
            ~clear_guard(){
                if(!committed)
                    _array._clear();
            }//()
        };//[]


        T* _data(){
            return std::launder(reinterpret_cast<T*>(m_storage));
        }//()
        const T* _data()const{
            return std::launder(reinterpret_cast<const T*>(m_storage));
        }//()


        //builds one element in the first free slot: it is counted only if the construction succeeds
        template <typename... ARGS>
        T* _emplace(ARGS &&...args){
            EDERA_MEM_ASSERT(m_size < N);
            void *_slot = m_storage + m_size * sizeof(T);
            T *_obj = nullptr;
            if constexpr (std::is_constructible<T, ARGS...>::value)
                _obj = ::new(_slot) T(std::forward<ARGS>(args)...);   //parentheses: same meaning as std emplace
            else
                _obj = ::new(_slot) T{std::forward<ARGS>(args)...};   //aggregates (struct vertex{x, y, z})
            ++m_size;
            return _obj;
        }//()


        void _clear()
        {
            if constexpr (!std::is_trivially_destructible<T>::value){
                T *_first = _data();
                for(size_t i = m_size; i > 0; --i)   //from the last one, never outside the array
                    (_first + (i - 1))->~T();
            }//-
            m_size = 0;
        }//()

        void _copy_from(const xarray &_a)
        {
            clear_guard guard{*this, false};
            for(size_t i = 0; i < _a.m_size; ++i)    //every element copies its own resources
                _emplace(_a._data()[i]);
            guard.committed = true;
        }//()

        void _move_from(xarray &&_a)
        {
            clear_guard guard{*this, false};
            T *_src = _a._data();
            for(size_t i = 0; i < _a.m_size; ++i)
                _emplace(std::move(_src[i]));
            guard.committed = true;
            _a._clear();                             //the source is left empty
        }//()



    private:
        alignas(T) unsigned char m_storage[N * sizeof(T)];   //raw memory: no element is built here up front
        size_t                   m_size{0};
    };//[]



}//{}

#endif //EDERA_FIX_ARRAY_H
