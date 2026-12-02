//
// Created by Fabio Gagliardi on 08/09/18.
//

#ifndef EDERA_DYN_STRING_H
#define EDERA_DYN_STRING_H

#include <charconv>

#include "edera/strings/string_utils.h"
#include "edera/strings/kns_string.h"
#include "edera/strings/fix_string.h"

#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"

namespace edera{


    //=====================================================================================
    //  dstring: string in a heap buffer, short strings inside the object
    //
    //  SHORT STRINGS: up to k_local_capacity (15) characters live inside the object,
    //  without any allocation (like std::string). Longer ones go to the heap.
    //  data()/c_str() of a short string change when the dstring is moved.
    //
    //  CAPACITY (same rules as darray)
    //  - length() characters are stored, room for capacity() (the final '\0' is extra);
    //    capacity() is never below k_local_capacity
    //  - reserve(n) restarts from scratch with room for n characters (n <= 15: inside)
    //  - expand(n) adds room for n characters, keeping the content
    //  - cat() never allocates: if the result does not fit it aborts
    //  - append_frw()/append_bkw() grow when needed (x2, or exactly the size needed)
    //  - assigning a longer string reallocates to exactly its length
    //  - reset() empties the string and keeps the memory, remove() frees the heap memory
    //
    //  C STRINGS: the content is a C string, an embedded '\0' ends it.
    //  c_str() and data() are never nullptr.
    //
    //  ALIASING: assign/cat/append accept a pointer inside this same string
    //
    //  COPY AND MOVE: copy has the same capacity, move is O(1)
    //
    //  THREAD SAFETY: not thread-safe. Protect a shared dstring with an external lock.
    //=====================================================================================
    class dstring
    {
    public:
        EDERA_STATIC_CONSTEXPR size_t k_local_capacity = 15;   //characters stored inside the object

        //=======================================
        //----REMOVE EXTENSION FROM FILE NAME
        //=======================================
        //"dir/name.ext" -> "dir/name"; no extension, or a dot only in the folders
        //or at the start of the name (".hidden"): the name is returned unchanged
        EDERA_STATIC_INLINE dstring remove_file_extension(const dstring &_file){
            const char *_name = _file.c_str();
            const char *_dot  = std::strrchr(_name, '.');
            if(_dot == nullptr)
                return _file;

            const char *_base = _name;   //start of the file name, after the last separator
            for(const char *_c = _name; *_c != '\0'; ++_c)
                if(*_c == '/' || *_c == '\\')
                    _base = _c + 1;

            if(_dot <= _base)
                return _file;

            dstring tmp;
            tmp._assign(_name, size_t(_dot - _name));
            return tmp;
        }//()



        //================================
        //----CONVERT NUMBER TO STRING
        //================================
        EDERA_STATIC_INLINE dstring to_string(size_t   v){ return _integer(v); }
        EDERA_STATIC_INLINE dstring to_string(uint32_t v){ return _integer(v); }
        EDERA_STATIC_INLINE dstring to_string(int32_t  v){ return _integer(v); }
        EDERA_STATIC_INLINE dstring to_string(float    v){ return _format("%f", double(v)); }



    public:
        //===============
        //----DEFAULT
        //===============
        dstring()noexcept{
            _forget();
        }//()

        ~dstring(){
            _release();
        }//()



        //====================
        //----CONSTRUCTORS
        //====================
        explicit dstring(const char *_str)EDERA_ERROR_IF_EMPTY_STRING{
            _forget();
            EDERA_MEM_ASSERT(_str);
            _assign(_str, std::strlen(_str));
        }//()

        explicit dstring(const kstring &_str){
            _forget();
            _assign(_str.c_str(), _str.length());
        }//()

        template <size_t N>
        explicit dstring(const xstring<N> &_str){
            _forget();
            _assign(_str.c_str(), _str.length());
        }//()

        dstring(const dstring &_str){
            _copy_from(_str);
        }//()

        dstring(dstring &&_str)noexcept{
            _forget();
            _steal(_str);
        }//()



        //========================
        //----ASSIGN OPERATORS
        //========================
        dstring& operator =(const char *_str)EDERA_ERROR_IF_EMPTY_STRING{
            EDERA_MEM_ASSERT(_str);
            _assign(_str, std::strlen(_str));
            return *this;
        }//()

        dstring& operator =(const kstring &_str){
            _assign(_str.c_str(), _str.length());
            return *this;
        }//()

        template <size_t N>
        dstring& operator =(const xstring<N> &_str){
            _assign(_str.c_str(), _str.length());
            return *this;
        }//()

        dstring& operator =(const dstring &_str){
            if(this != &_str){
                _release();
                _copy_from(_str);
            }//-
            return *this;
        }//()

        dstring& operator =(dstring &&_str)noexcept{
            if(this != &_str){
                _release();
                _steal(_str);
            }//-
            return *this;
        }//()



        //=============================
        //----CAPACITY AND CLEAR
        //=============================
        //restarts from scratch: the content is erased (use expand() to keep it)
        void reserve(size_t size){
            EDERA_MEM_ASSERT(size > 0);
            _release();
            if(size <= k_local_capacity)
                return;
            m_ptr      = static_cast<char*>(mem::allocate(mem::checked_add(size, 1)));
            m_ptr[0]   = '\0';
            m_capacity = size;
        }//()

        //adds room for size characters, keeping the content
        void expand(size_t size){
            EDERA_MEM_ASSERT(size > 0);
            _reallocate(mem::checked_add(capacity(), size));
        }//()

        //empties the string, keeps the memory
        void reset(){
            m_length = 0;
            m_ptr[0] = '\0';
        }//()

        //empties the string and frees the heap memory
        void remove(){
            _release();
        }//()



        //===========
        //----GET
        //===========
        const char* c_str()const{
            return m_ptr;
        }//()
        char* data(){
            return m_ptr;
        }//()



        //============
        //----INFO
        //============
        size_t length()const{
            return m_length;
        }//()
        size_t capacity()const{
            return _is_local() ? k_local_capacity : m_capacity;
        }//()
        bool empty()const{
            return m_length == 0;
        }//()

        bool find(const char *_str)const EDERA_ERROR_IF_EMPTY_STRING{
            EDERA_MEM_ASSERT(_str);
            return std::strstr(c_str(), _str) != nullptr;
        }//()



        //===============
        //----COMPARE
        //===============
        bool operator ==(const dstring &_str)const{
            return m_length == _str.m_length && std::memcmp(c_str(), _str.c_str(), m_length) == 0;
        }//()
        bool operator !=(const dstring &_str)const{
            return !(*this == _str);
        }//()



        //==========================================
        //----CONCATENATE in the reserved memory
        //==========================================
        void cat(const char *_str)EDERA_ERROR_IF_EMPTY_STRING{
            EDERA_MEM_ASSERT(_str);
            _insert(_str, std::strlen(_str), false, false);
        }//()
        void cat(const dstring &_str){
            _insert(_str.c_str(), _str.m_length, false, false);
        }//()



        //=======================================
        //----APPEND, growing when needed
        //=======================================
        //----forward: at the end
        void append_frw(const char *_str)EDERA_ERROR_IF_EMPTY_STRING{
            EDERA_MEM_ASSERT(_str);
            _insert(_str, std::strlen(_str), false, true);
        }//()
        void append_frw(const dstring &_str){
            _insert(_str.c_str(), _str.m_length, false, true);
        }//()

        //----backward: at the start
        void append_bkw(const char *_str)EDERA_ERROR_IF_EMPTY_STRING{
            EDERA_MEM_ASSERT(_str);
            _insert(_str, std::strlen(_str), true, true);
        }//()
        void append_bkw(const dstring &_str){
            _insert(_str.c_str(), _str.m_length, true, true);
        }//()



    private:
        bool _is_local()const{
            return m_ptr == m_local;
        }//(--)

        //true if _p points inside this string's buffer (content or final '\0')
        bool _inside(const char *_p)const{
            uintptr_t p = reinterpret_cast<uintptr_t>(_p);
            uintptr_t b = reinterpret_cast<uintptr_t>(m_ptr);
            return p >= b && p <= b + m_length;
        }//(--)

        //becomes a copy of ln characters at _str (which may point inside this string)
        void _assign(const char *_str, size_t ln){
            if(ln > capacity()){
                char *_buf = static_cast<char*>(mem::allocate(mem::checked_add(ln, 1)));
                std::memcpy(_buf, _str, ln);   //copy before freeing: _str may be in the old buffer
                _release();
                m_ptr      = _buf;
                m_capacity = ln;
            }//-
            else if(ln > 0)
                std::memmove(m_ptr, _str, ln);

            m_length  = ln;
            m_ptr[ln] = '\0';
        }//(--)

        //ln characters at _str go at the start (front) or at the end; grow: allowed to reallocate
        void _insert(const char *_str, size_t ln, bool front, bool grow){
            size_t total = mem::checked_add(m_length, ln);

            size_t old_cap = capacity();
            if(total > old_cap){
                EDERA_MEM_ASSERT(grow);   //cat(): does not fit in the reserved memory
                size_t doubled = old_cap > SIZE_MAX / 2 ? SIZE_MAX - 1 : old_cap * 2;
                size_t cap     = total > doubled ? total : doubled;
                char  *_buf    = static_cast<char*>(mem::allocate(mem::checked_add(cap, 1)));
                //build the result before freeing: _str may be in the old buffer
                char *_old_dst = _buf + (front ? ln : 0);
                char *_str_dst = _buf + (front ? 0 : m_length);
                std::memcpy(_old_dst, m_ptr, m_length);
                if(ln > 0)
                    std::memcpy(_str_dst, _str, ln);
                _release();
                m_ptr      = _buf;
                m_capacity = cap;
            }//-
            else if(ln > 0){
                if(front){
                    bool inside = _inside(_str);
                    std::memmove(m_ptr + ln, m_ptr, m_length);   //make room at the start
                    if(inside)
                        _str += ln;                               //the source moved with the content
                    std::memmove(m_ptr, _str, ln);
                }//-
                else
                    std::memmove(m_ptr + m_length, _str, ln);
            }//-

            m_length     = total;
            m_ptr[total] = '\0';
        }//(--)

        //moves the content to a new buffer with room for cap characters (cap >= m_length)
        void _reallocate(size_t cap){
            char *_buf = static_cast<char*>(mem::allocate(mem::checked_add(cap, 1)));
            std::memcpy(_buf, m_ptr, m_length + 1);
            size_t ln = m_length;
            _release();
            m_ptr      = _buf;
            m_length   = ln;
            m_capacity = cap;
        }//(--)

        //this owns no heap memory (new, or released): same capacity and content as the source
        void _copy_from(const dstring &_str){
            if(_str._is_local()){
                m_ptr = m_local;
                std::memcpy(m_local, _str.m_local, sizeof(m_local));
            }//-
            else{
                m_ptr      = static_cast<char*>(mem::allocate(mem::checked_add(_str.m_capacity, 1)));
                m_capacity = _str.m_capacity;
                std::memcpy(m_ptr, _str.m_ptr, _str.m_length + 1);
            }//-
            m_length = _str.m_length;
        }//(--)

        //this is empty and local: takes the content of the source, which becomes empty and local
        void _steal(dstring &_str){
            if(_str._is_local())
                std::memcpy(m_local, _str.m_local, _str.m_length + 1);   //short: copy the bytes
            else{
                m_ptr      = _str.m_ptr;                                 //long: take the buffer
                m_capacity = _str.m_capacity;
            }//-
            m_length = _str.m_length;
            _str._forget();
        }//(--)

        template <typename V>
        static dstring _integer(V v){
            char buffer[24];   //any 64-bit integer with sign
            std::to_chars_result r = std::to_chars(buffer, buffer + sizeof(buffer), v);
            EDERA_MEM_ASSERT(r.ec == std::errc{});
            dstring tmp;
            tmp._assign(buffer, size_t(r.ptr - buffer));
            return tmp;
        }//(--)

        template <typename V>
        static dstring _format(const char *_fmt, V v){
            int ln = std::snprintf(nullptr, 0, _fmt, v);
            EDERA_MEM_ASSERT(ln > 0);
            dstring tmp;
            tmp.reserve(size_t(ln));
            std::snprintf(tmp.m_ptr, size_t(ln) + 1, _fmt, v);
            tmp.m_length = size_t(ln);
            return tmp;
        }//(--)

        void _release(){
            if(!_is_local())
                mem::deallocate(m_ptr);
            _forget();
        }//(--)

        //empty and local (the heap buffer, if any, is not freed)
        void _forget(){
            m_ptr      = m_local;
            m_length   = 0;
            m_local[0] = '\0';
        }//(--)


    private:
        char   *m_ptr;      //m_local, or a heap buffer
        size_t  m_length;
        union{
            size_t m_capacity;                       //heap only: characters, the final '\0' not counted
            char   m_local[k_local_capacity + 1];    //short strings
        };
    };//[]

}//{}

#endif //EDERA_DYN_STRING_H
