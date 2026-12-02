//
// Created by Fabio Gagliardi on 02/09/18.
//

#ifndef EDERA_MEMORY_H
#define EDERA_MEMORY_H


#include <memory>
#include <utility>
#include <cstdio>
#include <cassert>
#include <cstdlib>
#include <cstddef>
#include <cinttypes>
#include <cstring>




#ifndef EDERA_CACHE_LINE_SIZE
#define EDERA_CACHE_LINE_SIZE 64
#endif

#ifndef EDERA_STR_EXPRESSION
#define EDERA_STR_EXPRESSION(x) #x
#endif


#ifndef EDERA_INLINE
#define EDERA_INLINE __attribute__((always_inline)) inline
#endif

#ifndef EDERA_STATIC_INLINE
#define EDERA_STATIC_INLINE static inline __attribute__((always_inline))
#endif

#ifndef EDERA_CONSTEXPR
#define EDERA_CONSTEXPR constexpr
#endif

#ifndef EDERA_STATIC_CONSTEXPR
#define EDERA_STATIC_CONSTEXPR static constexpr
#endif


#ifndef EDERA_RETURN_NONULL
#define EDERA_RETURN_NONULL __attribute__((returns_nonnull))
#endif

#ifndef EDERA_COLD_NORETURN
#define EDERA_COLD_NORETURN [[noreturn]] __attribute__((cold, noinline))
#endif

#ifndef EDERA_UNLIKELY
#define EDERA_UNLIKELY(expression) __builtin_expect(!!(expression), 0)
#endif

#ifndef EDERA_ERROR_IF
#define EDERA_ERROR_IF(expression, message)   __attribute__((diagnose_if(expression, message,"error")))
#endif

#ifndef EDERA_WARNING_IF
#if(__EMSCRIPTEN__)
#define EDERA_WARNING_IF(expression, message)
#else
#define EDERA_WARNING_IF(expression, message)   __attribute__((diagnose_if(expression, message,"warning")))
#endif
#endif





#ifndef EDERA_STRING_COLOR_RED
#define EDERA_STRING_COLOR_RED(string)    "\x1b[31m" string "\x1b[0m"
#endif

#ifndef EDERA_STRING_COLOR_GREEN
#define EDERA_STRING_COLOR_GREEN(string)  "\x1b[32m" string "\x1b[0m"
#endif

#ifndef EDERA_STRING_COLOR_YELLOW
#define EDERA_STRING_COLOR_YELLOW(string) "\x1b[33m" string "\x1b[0m"
#endif

#ifndef EDERA_STRING_COLOR_BLUE
#define EDERA_STRING_COLOR_BLUE(string)   "\x1b[34m" string "\x1b[0m"
#endif



namespace edera{

    //=========================
    //----ASSERT FAILURE
    //=========================
    //prints the failed assert and aborts
    EDERA_COLD_NORETURN inline void mem_assert_fail(const char *_expression, const char *_function, const char *_file, int line)
    {
        std::fprintf(stderr, EDERA_STRING_COLOR_RED("----MEMORY ERROR----\n"));
        std::fprintf(stderr, EDERA_STRING_COLOR_RED("\tEXPRESSION: ") EDERA_STRING_COLOR_BLUE("%s\n"), _expression);
        std::fprintf(stderr, EDERA_STRING_COLOR_RED("\tFUNCTION: ") EDERA_STRING_COLOR_BLUE("%s\n"), _function);
        std::fprintf(stderr, EDERA_STRING_COLOR_RED("\tFILE: ") EDERA_STRING_COLOR_BLUE("%s\n"), _file);
        std::fprintf(stderr, EDERA_STRING_COLOR_RED("\tLINE: ") EDERA_STRING_COLOR_BLUE("%d\n"), line);
        std::abort();
    }//()

}//{}



#ifndef EDERA_MEM_ASSERT
#define EDERA_MEM_ASSERT(expr) \
    do{\
        if(EDERA_UNLIKELY(!(expr)))\
            ::edera::mem_assert_fail(EDERA_STR_EXPRESSION(expr), __PRETTY_FUNCTION__, __FILE__, __LINE__);\
    }while(0)
#endif

//----two assertion levels:
//    EDERA_MEM_ASSERT   -> safety checks (bounds, overflow, null): always active, also in Release
//    EDERA_DEBUG_ASSERT -> expensive or debug-only checks: active only when EDERA_DEBUG is set
#ifndef EDERA_DEBUG_ASSERT
#if defined(EDERA_DEBUG) && EDERA_DEBUG
#define EDERA_DEBUG_ASSERT(expr) EDERA_MEM_ASSERT(expr)
#else
#define EDERA_DEBUG_ASSERT(expr) do{ (void)sizeof(expr); }while(0)   //not evaluated, still compiled
#endif
#endif

namespace edera{

    struct mem{
        typedef uint16_t  offset_t;




        //=========================
        //----POINTER ALIGNMENT
        //=========================

        template <typename T>
        EDERA_STATIC_INLINE T* align_ptr(void *_ptr, size_t align){
            const uintptr_t address = reinterpret_cast<uintptr_t>(_ptr);
            const uintptr_t addr_aligned = _aligned_address(address, align);
            return reinterpret_cast<T *>(addr_aligned);
        }//()




        //=======================================
        //----SIZE ARITHMETIC (overflow checked)
        //=======================================
        EDERA_STATIC_INLINE size_t checked_add(size_t a, size_t b)
        {
            size_t result = 0;
            EDERA_MEM_ASSERT(!__builtin_add_overflow(a, b, &result));   //size overflow
            return result;
        }//()

        EDERA_STATIC_INLINE size_t checked_mul(size_t a, size_t b)
        {
            size_t result = 0;
            EDERA_MEM_ASSERT(!__builtin_mul_overflow(a, b, &result));   //size overflow
            return result;
        }//()




        //=======================================
        //----MEMORY ACCLOCATION/DEALLOCATION
        //=======================================

        EDERA_STATIC_INLINE void* allocate(size_t size)EDERA_RETURN_NONULL
        {
            void *_ptr = std::malloc(size);
            EDERA_MEM_ASSERT(_ptr);
            return _ptr;
        }//()

        EDERA_STATIC_INLINE void deallocate(void *_ptr)
        {
            EDERA_MEM_ASSERT(_ptr);
            std::free(_ptr);
        }//()




        EDERA_STATIC_INLINE  void* allocate_align(size_t size, size_t align)EDERA_RETURN_NONULL
        {
            EDERA_MEM_ASSERT(align > 0 && (align & (align - 1)) == 0);   //power of 2
            EDERA_MEM_ASSERT(align <= size_t(UINT16_MAX));               //offset must fit in offset_t

            size_t sizeof_offset = sizeof(offset_t);
            size_t sizeof_header = sizeof_offset + (align - 1);

            void *_tmp_ptr = std::malloc(checked_add(size, sizeof_header));
            EDERA_MEM_ASSERT(_tmp_ptr);
            void *_aln_ptr = reinterpret_cast<void *>(_aligned_address(uintptr_t(_tmp_ptr) + sizeof_offset, align));

            offset_t  *_offset = reinterpret_cast<offset_t *>(_aln_ptr) - 1;
            *_offset = offset_t(uintptr_t(_aln_ptr) - uintptr_t(_tmp_ptr));

            return _aln_ptr;
        }//()


        EDERA_STATIC_INLINE  void deallocate_align(void *_ptr)
        {
            EDERA_MEM_ASSERT(_ptr);

            size_t offset = size_t(*(reinterpret_cast<offset_t *>(_ptr) - 1));

            uint8_t *_aln_ptr = reinterpret_cast<uint8_t *>(_ptr);
            void    *_org_ptr = reinterpret_cast<void *>(_aln_ptr - offset);
            std::free(_org_ptr);
        }//()




        //=======================================
        //----POINTER UTILS
        //=======================================

        //----[offset]
        EDERA_STATIC_INLINE void* ptr_offset_forward(const void *_ptr, size_t size)noexcept   //may return nullptr: (nullptr, 0)
        {
            return reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(_ptr) + static_cast<uintptr_t>(size));
        }//()
        EDERA_STATIC_INLINE void* ptr_offset_backward(const void *_ptr, size_t size)noexcept   //may return nullptr: (nullptr, 0)
        {
            return reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(_ptr) - static_cast<uintptr_t>(size));
        }//()

        //----[distance]
        EDERA_STATIC_INLINE size_t uintptr_distance(const void *_a, const void *_b)
        {
            return size_t (reinterpret_cast<uintptr_t >(_b) - reinterpret_cast<uintptr_t >(_a));
        }//()


        //----[compare]
        EDERA_STATIC_INLINE bool ptr_isequal(const void *_a, const void *_b) noexcept
        {
            return (reinterpret_cast<uintptr_t>(_a) == reinterpret_cast<uintptr_t>(_b));
        }//()
        EDERA_STATIC_INLINE bool ptr_islssequal(const void *_a, const void *_b) noexcept
        {
            return (reinterpret_cast<uintptr_t>(_a) <= reinterpret_cast<uintptr_t>(_b));
        }//()
        EDERA_STATIC_INLINE bool ptr_isgreaterequal(const void *_a, const void *_b) noexcept
        {
            return (reinterpret_cast<uintptr_t>(_a) >= reinterpret_cast<uintptr_t>(_b));
        }//()
        EDERA_STATIC_INLINE bool ptr_isless(const void *_a, const void *_b) noexcept
        {
            return (reinterpret_cast<uintptr_t>(_a) < reinterpret_cast<uintptr_t>(_b));
        }//()
        EDERA_STATIC_INLINE bool ptr_isgreater(const void *_a, const void *_b) noexcept
        {
            return (reinterpret_cast<uintptr_t>(_a) > reinterpret_cast<uintptr_t>(_b));
        }//()




    private:
        EDERA_STATIC_CONSTEXPR uintptr_t _aligned_address(uintptr_t address, size_t align)
        {
            return ( (address + (align - 1)) & ~(align - 1) );
        }//(--)
    };//[]

}//{}

#endif //EDERA_MEMORY_H
