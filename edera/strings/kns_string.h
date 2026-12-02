//
// Created by Fabio Gagliardi on 08/09/18.
//

#ifndef EDERA_KNS_STRING_H
#define EDERA_KNS_STRING_H

#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"


namespace edera{


    //=====================================================================================
    //  kstring: read-only view of a string literal (pointer + length, no copy)
    //
    //  LIFETIME
    //  - kstring does not own the characters: build it from string literals, or from
    //    char arrays that outlive it
    //  - length is N - 1: the whole array except its final '\0' (checked)
    //
    //  EMPTY: a default kstring is "" (c_str() is never nullptr)
    //
    //  THREAD SAFETY: read-only, safe to read from many threads. Assigning a shared
    //  kstring while other threads read it needs an external lock.
    //=====================================================================================
    class kstring
    {
    public:
        //===============
        //----DEFAULT
        //===============
        EDERA_CONSTEXPR kstring() = default;



        //====================
        //----CONSTRUCTORS
        //====================
        template <size_t N>
        EDERA_CONSTEXPR explicit kstring(const char(&_a)[N])
                :m_ptr   {_a}
                ,m_length{N - 1}
        {
            EDERA_MEM_ASSERT(_a[N - 1] == '\0');   //not a C string
        }//()



        //========================
        //----ASSIGN OPERATORS
        //========================
        template <size_t N>
        EDERA_CONSTEXPR kstring& operator =(const char(&_a)[N]){
            EDERA_MEM_ASSERT(_a[N - 1] == '\0');   //not a C string
            m_ptr    = _a;
            m_length = N - 1;
            return *this;
        }//()



        //================
        //----GET DATA
        //================
        EDERA_CONSTEXPR const char* c_str()const{
            return m_ptr;
        }//()



        //============
        //----INFO
        //============
        EDERA_CONSTEXPR size_t length()const{
            return m_length;
        }//()
        EDERA_CONSTEXPR bool empty()const{
            return m_length == 0;
        }//()



        //==============
        //----COMPARE
        //==============
        bool operator ==(const kstring &_str)const{
            return m_length == _str.m_length && std::memcmp(m_ptr, _str.m_ptr, m_length) == 0;
        }//()
        bool operator !=(const kstring &_str)const{
            return !(*this == _str);
        }//()


    private:
        const char *m_ptr    = "";
        size_t      m_length = 0;
    };//[]


}//{}


#endif //EDERA_KNS_STRING_H
