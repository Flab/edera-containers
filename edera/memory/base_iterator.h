//
// Created by Fabio Gagliardi on 04/09/18.
//

#ifndef EDERA_BASE_ITERATOR_H
#define EDERA_BASE_ITERATOR_H

#include "edera/memory/memory.h"

namespace edera{

    //======================
    //----ITERATOR
    //======================
    template<typename T>
    class base_iterator
    {
    public:
        EDERA_CONSTEXPR base_iterator()
                :m_ptr{nullptr}
        {}//()

        ~base_iterator() = default;

        EDERA_CONSTEXPR explicit base_iterator(T *_ptr)
                :m_ptr{_ptr}
        {}//()

        EDERA_CONSTEXPR base_iterator(const base_iterator &_i)
                :m_ptr{_i.m_ptr}
        {}//()




        EDERA_CONSTEXPR base_iterator& operator =(T *_ptr){
            m_ptr = _ptr;
            return *this;
        }//()

        EDERA_CONSTEXPR base_iterator& operator =(const base_iterator &_i){
            m_ptr = _i.m_ptr;
            return *this;
        }//()




        EDERA_CONSTEXPR base_iterator& operator ++(){
            m_ptr++;
            return *this;
        }//()

        EDERA_CONSTEXPR base_iterator& operator --(){
            m_ptr--;
            return *this;
        }//()




        EDERA_CONSTEXPR T& operator *()const{
            return *m_ptr;
        }//()




        EDERA_CONSTEXPR bool operator ==(const base_iterator &_i)const{
            return mem::ptr_isequal(m_ptr, _i.m_ptr);
        }//()

        EDERA_CONSTEXPR bool operator !=(const base_iterator &_i)const{
            return !mem::ptr_isequal(m_ptr, _i.m_ptr);
        }//()



        EDERA_CONSTEXPR bool empty()const{
            return m_ptr == nullptr;
        }//()

    protected:
        T *m_ptr;
    };//[]




    //============================
    //----CONST ITERATOR
    //============================
    template<typename T>
    class base_const_iterator
    {
    public:
        EDERA_CONSTEXPR base_const_iterator()
                :m_ptr{nullptr}
        {}//()

        ~base_const_iterator() = default;


        EDERA_CONSTEXPR explicit base_const_iterator(const T *_ptr)
                :m_ptr{_ptr}
        {}//()

        EDERA_CONSTEXPR base_const_iterator(const base_const_iterator &_i)
                :m_ptr{_i.m_ptr}
        {}//()




        EDERA_CONSTEXPR base_const_iterator& operator =(const T *_ptr){
            m_ptr = _ptr;
            return *this;
        }//()

        EDERA_CONSTEXPR base_const_iterator& operator =(const base_const_iterator &_i){
            m_ptr = _i.m_ptr;
            return *this;
        }//()




        EDERA_CONSTEXPR base_const_iterator& operator ++(){
            m_ptr++;
            return *this;
        }//()

        EDERA_CONSTEXPR base_const_iterator& operator --(){
            m_ptr--;
            return *this;
        }//()




        EDERA_CONSTEXPR const T& operator *()const{
            return *m_ptr;
        }//()





        EDERA_CONSTEXPR bool operator ==(const base_const_iterator &_i)const{
            return mem::ptr_isequal(m_ptr, _i.m_ptr);
        }//()

        EDERA_CONSTEXPR bool operator !=(const base_const_iterator &_i)const{
            return !mem::ptr_isequal(m_ptr, _i.m_ptr);
        }//()




        EDERA_CONSTEXPR bool empty()const{
            return m_ptr == nullptr;
        }//()

    protected:
        const T *m_ptr;
    };//[]


}//{}

#endif //EDERA_BASE_ITERATOR_H
