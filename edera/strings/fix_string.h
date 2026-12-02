//
// Created by Fabio Gagliardi on 08/09/18.
//

#ifndef EDERA_FIX_STRING_H
#define EDERA_FIX_STRING_H

#include <charconv>

#include "edera/strings/string_utils.h"
#include "edera/strings/kns_string.h"

#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"
#include "edera/memory/relocatable.h"

namespace edera{


    //=====================================================================================
    //  xstring<N>: string stored inside the object, in a char[N] buffer
    //
    //  CAPACITY
    //  - holds at most N - 1 characters plus the final '\0' (capacity() == N - 1)
    //  - never allocates: a string that does not fit aborts (also in Release),
    //    to_string() included
    //
    //  C STRINGS: the content is a C string, an embedded '\0' ends it
    //
    //  COPY: copies only length() + 1 bytes, noexcept
    //
    //  THREAD SAFETY: not thread-safe. Protect a shared xstring with an external lock.
    //=====================================================================================
    template <size_t N>
    class xstring
    {
        static_assert(N > 0, "xstring: N must be at least 1 (room for the final '\\0')");

    public:
        //================================
        //----CONVERT NUMBER TO STRING
        //================================
        EDERA_STATIC_INLINE xstring to_string(float    v){ return _format("%f", double(v)); }
        EDERA_STATIC_INLINE xstring to_string(uint32_t v){ return _integer(v); }
        EDERA_STATIC_INLINE xstring to_string(int32_t  v){ return _integer(v); }



    public:
        //===============
        //----DEFAULT
        //===============
        xstring()noexcept{
            m_string[0] = '\0';
        }//()



        //====================
        //----CONSTRUCTORS
        //====================
        explicit xstring(const char *_str)EDERA_ERROR_IF_EMPTY_STRING{
            EDERA_MEM_ASSERT(_str);
            _assign(_str, std::strlen(_str));
        }//()

        explicit xstring(const kstring &_str){
            _assign(_str.c_str(), _str.length());
        }//()

        xstring(const xstring &_str)noexcept{
            _assign(_str.m_string, _str.m_length);
        }//()



        //========================
        //----ASSIGN OPERATORS
        //========================
        xstring& operator =(const char *_str)EDERA_ERROR_IF_EMPTY_STRING{
            EDERA_MEM_ASSERT(_str);
            _assign(_str, std::strlen(_str));   //_str may point inside this string
            return *this;
        }//()
        xstring& operator =(const kstring &_str){
            _assign(_str.c_str(), _str.length());
            return *this;
        }//()
        xstring& operator =(const xstring &_str)noexcept{
            if(this != &_str)
                _assign(_str.m_string, _str.m_length);
            return *this;
        }//()



        //==============
        //----APPEND
        //==============
        void append(const char *_str)EDERA_ERROR_IF_EMPTY_STRING{
            EDERA_MEM_ASSERT(_str);
            _append(_str, std::strlen(_str));   //_str may point inside this string
        }//()
        void append(const kstring &_str){
            _append(_str.c_str(), _str.length());
        }//()
        void append(const xstring &_str){
            _append(_str.m_string, _str.m_length);   //also with itself
        }//()



        //===========
        //----GET
        //===========
        const char* c_str()const{
            return m_string;
        }//()



        //============
        //----INFO
        //============
        size_t length()const{
            return m_length;
        }//()
        EDERA_STATIC_CONSTEXPR size_t capacity(){
            return N - 1;
        }//()
        bool empty()const{
            return m_length == 0;
        }//()



        //===============
        //----COMPARE
        //===============
        bool operator ==(const xstring &_str)const{
            return m_length == _str.m_length && std::memcmp(m_string, _str.m_string, m_length) == 0;
        }//()
        bool operator !=(const xstring &_str)const{
            return !(*this == _str);
        }//()



        //==============
        //----CLEAR
        //==============
        void clear(){
            m_length    = 0;
            m_string[0] = '\0';
        }//()



    private:
        //memmove: the source may overlap this buffer
        void _assign(const char *_str, size_t ln){
            EDERA_MEM_ASSERT(ln < N);   //does not fit
            std::memmove(m_string, _str, ln);
            m_string[ln] = '\0';
            m_length     = ln;
        }//(--)

        void _append(const char *_str, size_t ln){
            size_t total = mem::checked_add(m_length, ln);
            EDERA_MEM_ASSERT(total < N);   //does not fit
            std::memmove(m_string + m_length, _str, ln);
            m_string[total] = '\0';
            m_length        = total;
        }//(--)

        template <typename V>
        static xstring _integer(V v){
            xstring tmp;
            std::to_chars_result r = std::to_chars(tmp.m_string, tmp.m_string + (N - 1), v);
            EDERA_MEM_ASSERT(r.ec == std::errc{});   //does not fit
            tmp.m_length = size_t(r.ptr - tmp.m_string);
            *r.ptr = '\0';
            return tmp;
        }//(--)

        template <typename V>
        static xstring _format(const char *_fmt, V v){
            xstring tmp;
            int ln = std::snprintf(tmp.m_string, N, _fmt, v);
            EDERA_MEM_ASSERT(ln >= 0 && size_t(ln) < N);   //does not fit
            tmp.m_length = size_t(ln);
            return tmp;
        }//(--)


    private:
        size_t m_length = 0;
        char   m_string[N];
    };//[]

    //plain bytes, no pointer to itself: a memcpy moves it (block containers, see relocatable.h)
    template <size_t N>
    struct is_trivially_relocatable<xstring<N>> : std::true_type {};

}//{}


#endif //EDERA_FIX_STRING_H
