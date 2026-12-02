//
// Created by Fabio Gagliardi on 03/09/18.
//

#ifndef EDERA_KNS_ARRAY_H
#define EDERA_KNS_ARRAY_H

#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"

#include <utility>


namespace edera{


    //=====================================================================================
    //  karray: exactly N elements of T inside the object, always alive (like std::array)
    //
    //  LIFETIME
    //  - all N elements are built with the karray and destroyed with it
    //  - karray() default-initializes them: a trivial T (int, float, ...) is left
    //    uninitialized, use karray<T, N> a{} to zero it
    //  - karray(const T(&)[N]) copy-constructs each element: T needs no default constructor
    //  - operator[] is bounds checked also in Release
    //
    //  SIZE AND MOVE
    //  - sizeof(karray) == N * sizeof(T). A large N as a local variable can overflow the
    //    stack: make it static, a member, or use darray
    //  - move and copy are O(n): every element is moved/copied one by one
    //  - trivially copyable when T is
    //
    //  THREAD SAFETY: not thread-safe. Different elements can be used from different
    //  threads at the same time; the same element needs an external lock.
    //=====================================================================================
    template <typename T, size_t N>
    class karray
    {
        static_assert(N > 0, "karray: N must be greater than 0");   //a zero-length array is not standard C++

    public:

        //contiguous elements: a pointer is a full random access iterator (std algorithms, range-for)
        using iterator       = T*;
        using const_iterator = const T*;



    public:
        //===============
        //----DEFAULT
        //===============
        EDERA_CONSTEXPR  karray()= default;
        ~karray()= default;





        //====================
        //----CONSTRUCTORS
        //====================
        //each element is copy-constructed from _a: T needs no default constructor
        EDERA_CONSTEXPR explicit karray(const T(&_a)[N])
            : karray(_a, std::make_index_sequence<N>{})
        {
        }//()

        EDERA_CONSTEXPR karray(const karray &_a) = default;
        EDERA_CONSTEXPR karray(karray &&_a) = default;





        //========================
        //----ASSIGN OPERATORS
        //========================
        EDERA_CONSTEXPR karray& operator =(const T(&_a)[N])
        {
            _copy(_a);
            return *this;
        }//()

        EDERA_CONSTEXPR karray& operator =(const karray &_a) = default;
        EDERA_CONSTEXPR karray& operator =(karray &&_a) = default;




        //=======================
        //----ALLOCATION INFO
        //=======================
        EDERA_CONSTEXPR size_t size()const
        {
            return N;
        }//()




        //================
        //----GET DATA
        //================
        EDERA_CONSTEXPR T* data()
        {
            return m_data;
        }//()

        EDERA_CONSTEXPR const T* data()const
        {
            return m_data;
        }//()




        EDERA_CONSTEXPR const T& operator [](size_t index)const
        {
            EDERA_MEM_ASSERT(index < N);   //also in Release
            return *(m_data + index);
        }//()




        EDERA_CONSTEXPR T& operator [](size_t index)
        {
            EDERA_MEM_ASSERT(index < N);   //also in Release
            return *(m_data + index);
        }//()




        //====================
        //----GET ITERATOR
        //====================
        EDERA_CONSTEXPR iterator begin()
        {
            return m_data;
        }//()

        EDERA_CONSTEXPR iterator end()
        {
            return m_data + N;
        }//()

        EDERA_CONSTEXPR const_iterator begin()const
        {
            return m_data;
        }//()

        EDERA_CONSTEXPR const_iterator end()const
        {
            return m_data + N;
        }//()




    private:
        template <size_t... I>
        EDERA_CONSTEXPR karray(const T(&_a)[N], std::index_sequence<I...>)
            : m_data{ _a[I]... }
        {
        }//()

        EDERA_CONSTEXPR void _copy(const T *_data){
            for(size_t i = 0; i < N; ++i)
                *(m_data + i) = *(_data + i);
        }//()



    private:
        T m_data[N];
    };//[]


}//{}


#endif //EDERA_KNS_ARRAY_H
