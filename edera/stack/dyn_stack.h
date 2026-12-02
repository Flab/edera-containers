//
// Created by Fabio Gagliardi on 07/09/18.
//

#ifndef EDERA_DYN_STACK_H
#define EDERA_DYN_STACK_H

#include <utility>

#include "edera/array/dyn_array.h"


namespace edera{

    //=====================================================================================
    //  dstack: LIFO of T in a darray (linear_allocator)
    //
    //  a thin adapter over darray: same memory rules
    //  - reserve(n) first: push()/emplace() never allocate, on a full stack they abort
    //  - growth is explicit: expand(n), or push_expand()/emplace_expand() (x2)
    //  - reserve() destroys every element; expand() invalidates references to elements
    //  - top() on an empty stack aborts; pop() on an empty stack does nothing
    //  - copy is element by element, move is O(1)
    //
    //  THREAD SAFETY: not thread-safe. Protect a shared dstack with an external lock.
    //=====================================================================================
    template <typename T, size_t ALIGNMENT = alignof(T)>
    class dstack
    {
    public:
        dstack() = default;
        explicit dstack(size_t numof_elements){
            m_data.reserve(numof_elements);
        }//()



        //===========================
        //----ALLOCATE RAW MEMORY
        //===========================
        void reserve(size_t size){
            m_data.reserve(size);
        }//()
        void expand(size_t size){
            m_data.expand(size);
        }//()



        //=======================
        //----INSERT & REMOVE
        //=======================
        void push(const T &_o){
            m_data.push(_o);
        }//()
        void push(T &&_o){
            m_data.push(std::move(_o));
        }//()
        void push_expand(const T &_o){
            m_data.push_expand(_o);
        }//()
        void push_expand(T &&_o){
            m_data.push_expand(std::move(_o));
        }//()

        template <typename... ARGS>
        T& emplace(ARGS &&...args){
            return m_data.emplace(std::forward<ARGS>(args)...);
        }//()
        template <typename... ARGS>
        T& emplace_expand(ARGS &&...args){
            return m_data.emplace_expand(std::forward<ARGS>(args)...);
        }//()

        void pop(){
            m_data.pop();
        }//()

        void clear(){
            m_data.clear();
        }//()



        //================
        //----GET DATA
        //================
        T& top(){
            EDERA_MEM_ASSERT(!m_data.empty());
            return m_data.data()[m_data.size() - 1];
        }//()
        const T& top()const{
            EDERA_MEM_ASSERT(!m_data.empty());
            return m_data.data()[m_data.size() - 1];
        }//()



        //============
        //----INFO
        //============
        size_t size()const{
            return m_data.size();
        }//()
        size_t capacity()const{
            return m_data.capacity();
        }//()
        bool empty()const{
            return m_data.empty();
        }//()
        bool full()const{
            return m_data.full();
        }//()



        //============
        //----LOG
        //============
        void log(){
            m_data.log();
        }//()
        void log(const char *_file){
            m_data.log(_file);
        }//()


    private:
        darray<T, ALIGNMENT> m_data;
    };//[]


}//{}


#endif //EDERA_DYN_STACK_H
