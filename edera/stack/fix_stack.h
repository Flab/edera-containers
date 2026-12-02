//
// Created by Fabio Gagliardi on 07/09/18.
//

#ifndef EDERA_FIX_STACK_H
#define EDERA_FIX_STACK_H

#include <utility>

#include "edera/array/fix_array.h"

namespace edera{

    //=====================================================================================
    //  xstack: LIFO of up to N elements of T in a fixed buffer inside the object
    //
    //  a thin adapter over xarray: same lifetime rules (raw buffer, only live elements
    //  are constructed/destroyed, T needs no default constructor), same size caveat
    //  (sizeof(xstack) ~ N * sizeof(T)).
    //  - push()/emplace() on a full stack abort (check full())
    //  - top() on an empty stack aborts; pop() on an empty stack does nothing
    //
    //  THREAD SAFETY: not thread-safe. Protect a shared xstack with an external lock.
    //=====================================================================================
    template <typename T, size_t N>
    class xstack
    {
    public:
        //=======================
        //----INSERT & REMOVE
        //=======================
        void push(const T &_o){
            m_data.push(_o);
        }//()
        void push(T &&_o){
            m_data.push(std::move(_o));
        }//()

        template <typename... ARGS>
        T& emplace(ARGS &&...args){
            return m_data.emplace(std::forward<ARGS>(args)...);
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
        const T& top()const{
            EDERA_MEM_ASSERT(!m_data.empty());
            return m_data[m_data.size() - 1];
        }//()
        T& top(){
            EDERA_MEM_ASSERT(!m_data.empty());
            return m_data[m_data.size() - 1];
        }//()



        //=============
        //----INFO
        //=============
        size_t size()const{
            return m_data.size();
        }//()
        static constexpr size_t capacity(){
            return N;
        }//()
        bool empty()const{
            return m_data.empty();
        }//()
        bool full()const{
            return m_data.full();
        }//()


    private:
        xarray<T, N> m_data;
    };//[]

}//{}

#endif //EDERA_FIX_STACK_H
