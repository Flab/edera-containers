//
// Created by Fabio Gagliardi on 03/09/18.
//

#ifndef EDERA_DYN_ARRAY_H
#define EDERA_DYN_ARRAY_H

#include <type_traits>

#include "edera/allocators/linear_allocator.h"

namespace edera{


    //=====================================================================================
    //  darray: contiguous array of T in a linear_allocator
    //
    //  CAPACITY
    //  memory is projected onto the hardware at initialization (reserve), then used as it is:
    //  - push()/insert() never allocate: on a full array they abort
    //  - growth is always explicit: expand(n), or push_expand() that doubles a full array
    //
    //  INVALIDATION
    //  - reserve() destroys every element and restarts from scratch
    //  - expand() keeps the elements, but moves them to a new buffer: pointers, references
    //    and iterators taken before expand() are invalidated, like std::vector
    //
    //  PERFORMANCE
    //  - operator[] is bounds checked also in Release: the check stops loop vectorization
    //  - hot loops: use range-for, iterators (std algorithms) or data(), as fast as std::vector
    //
    //  THREAD SAFETY: not thread-safe. Protect a shared darray with an external lock.
    //=====================================================================================
    template<typename T, size_t ALIGNMENT = alignof(T)>
    class darray
    {
        static_assert(ALIGNMENT > 0 && (ALIGNMENT & (ALIGNMENT - 1)) == 0, "darray: ALIGNMENT must be a power of 2");
        static_assert(ALIGNMENT >= alignof(T),                             "darray: ALIGNMENT must be at least alignof(T)");

    public:

        //contiguous elements: a pointer is a full random access iterator (std algorithms, range-for)
        using iterator       = T*;
        using const_iterator = const T*;



    public:
        //===============
        //----DEFAULT
        //===============
        EDERA_CONSTEXPR darray()
            :m_allocator{}
        {}//()
        ~darray(){
            _clear();
        }//()

        explicit darray(size_t numof_elements)
            EDERA_ERROR_IF(numof_elements == 0, "dynamic array size must be greater than 0")
        {
            _reserve_and_init(numof_elements);
        }//()





        //====================
        //----CONSTRUCTORS
        //====================
        darray(const darray &_a)
                :m_allocator{}
        {
            _copy_from(_a);
        }//()
        darray(darray &&_a)noexcept
                :m_allocator{std::move(_a.m_allocator)}
        {}//()


        //========================
        //----ASSIGN OPERATORS
        //========================
        darray& operator =(const darray &_a)
        {
            if(this != &_a){
                _clear();   //destroy the current elements before copying
                _copy_from(_a);
            }//-
            return *this;
        }//()
        darray& operator =(darray &&_a)noexcept {
            if(this != &_a){
                _clear();   //destroy the current elements before taking the new ones
                m_allocator.move_from(std::move(_a.m_allocator));
            }//-
            return *this;
        }//()




        //===========================
        //----ALLOCATE RAW MEMORY
        //===========================
        void reserve(size_t size)
            EDERA_ERROR_IF(size == 0, "dynamic array size must be greater than 0")
        {
            _clear();   //reserve restarts from scratch: destroy the elements first (use expand() to keep them)
            m_allocator.reserve(mem::checked_mul(size, sizeof(T)), ALIGNMENT);
        }//()




        //====================
        //----RESIZE ARRAY
        //====================
        void expand(size_t size)
            EDERA_ERROR_IF(size == 0, "dynamic array size must be greater than 0")
        {
            if constexpr (std::is_trivially_copyable<T>::value){
                m_allocator.expand(mem::checked_mul(size, sizeof(T)), ALIGNMENT);   //trivial types: bytes copy is a valid move
            }
            else{
                //every element is moved by its own constructor (copied if the move may throw):
                //if something throws, this array is left untouched and grown destroys what it built
                darray grown;
                grown.m_allocator.reserve(mem::checked_add(m_allocator.capacity(), mem::checked_mul(size, sizeof(T))), ALIGNMENT);

                const size_t n = this->size();
                T *_first = reinterpret_cast<T*>(m_allocator.data());
                for(size_t i = 0; i < n; ++i)
                    grown._emplace(std::move_if_noexcept(_first[i]));

                _clear();
                m_allocator.move_from(std::move(grown.m_allocator));
            }//-
        }//()

        void append(const darray &_a){
            const size_t n          = _a.size();        //read before pushing: works also for a.append(a)
            const size_t free_slots = capacity() - size();
            if(n > free_slots)
                expand(n - free_slots);                  //exact room, before the loop: the buffer does not move while copying

            for(size_t i = 0; i < n; ++i)
                push(_a[i]);
        }//()




        //=================
        //----PUSH DATA
        //=================
        void push(const T &_o){
            _emplace(_o);
        }//()
        void push(T &&_o){
            _emplace(std::move(_o));
        }//()


        //=====================
        //----EMPLACE DATA
        //=====================
        //builds the element directly in the array from its constructor arguments: no temporary
        template <typename... ARGS>
        T& emplace(ARGS &&...args){
            return *_emplace(std::forward<ARGS>(args)...);
        }//()

        //like emplace(), but a full array grows (x2, or 1 if empty)
        template <typename... ARGS>
        T& emplace_expand(ARGS &&...args){
            if(full()){
                T value = _make(std::forward<ARGS>(args)...);   //build first: args may refer to elements of this array
                _grow();
                return *_emplace(std::move(value));
            }//-
            return *_emplace(std::forward<ARGS>(args)...);
        }//()


        //like push(), but a full array grows (x2, or 1 if empty): the reallocation is explicit in the name
        void push_expand(const T &_o){
            if(full()){
                T value{_o};             //copy first: _o may be an element of this array, expand() moves them
                _grow();
                _emplace(std::move(value));
            }
            else{
                _emplace(_o);
            }//-
        }//()
        void push_expand(T &&_o){
            if(full()){
                T value{std::move(_o)};  //take it first: _o may be an element of this array
                _grow();
                _emplace(std::move(value));
            }
            else{
                _emplace(std::move(_o));
            }//-
        }//()


        void pop(){
            if(!m_allocator.empty()){
                T *_it = reinterpret_cast<T*>(m_allocator.data((size() - 1) * sizeof(T)));
                _it->~T();
                m_allocator.deallocate(sizeof(T));
            }//-
        }//()




        //=====================
        //----ALLOCATE DATA
        //=====================
        iterator insert(){
            return iterator{_emplace()};
        }//()




        //==================
        //----CLEAR DATA
        //==================
        void clear(){
            _clear();
        }//()




        //================
        //----GET DATA
        //================
        EDERA_INLINE T* data(){
            return reinterpret_cast<T*>(m_allocator.data());   //nullptr when nothing is reserved
        }//()

        EDERA_INLINE const T* data()const{
            return reinterpret_cast<const T*>(m_allocator.data());
        }//()


        EDERA_INLINE const T& operator [](size_t index)const{
            EDERA_MEM_ASSERT(index < size());   //only constructed elements
            return *(reinterpret_cast<const T*>(m_allocator.data(index * sizeof(T))));
        }//()

        EDERA_INLINE T& operator [](size_t index){
            EDERA_MEM_ASSERT(index < size());   //only constructed elements
            return *(reinterpret_cast<T*>(m_allocator.data(index * sizeof(T))));
        }//()




        //====================
        //----GET ITERATOR
        //====================
        iterator begin(){
            return iterator{(reinterpret_cast<T *>(m_allocator.data(0)))};
        }//()

        iterator end(){
            return iterator{(reinterpret_cast<T*>(m_allocator.data(size() * sizeof(T))))};
        }//()


        const_iterator begin()const{
            return const_iterator{(reinterpret_cast<const T*>(m_allocator.data(0)))};
        }//()

        const_iterator end()const{
            return const_iterator{(reinterpret_cast<const T*>(m_allocator.data(size() * sizeof(T))))};
        }//()


        iterator at(size_t index){
            EDERA_MEM_ASSERT(index <= size());   //size() is the end position
            return iterator{reinterpret_cast<T*>(m_allocator.data(index * sizeof(T)))};
        }//()




        //============
        //----INFO
        //============
        size_t size()const{
            return m_allocator.current_offset() / sizeof(T);
        }//()
        size_t capacity()const{
            return m_allocator.capacity() / sizeof(T);
        }//()


        bool empty()const{
            return m_allocator.empty();
        }//()
        bool full()const{
            return m_allocator.full();
        }//()


        EDERA_INLINE size_t allocation_size()const{
            return m_allocator.capacity();   //reserved bytes
        }//()




        //============
        //----LOG
        //============
        void log(){
            m_allocator.memory_log();
        }//()

        void log(const char *_file){
            m_allocator.memory_log(_file);
        }//()





    private:
        //==========================
        //----EXCEPTION GUARDS
        //==========================
        //RAII guards, no try/catch: they work also with -fno-exceptions

        //gives back the slot if the constructor of T throws
        struct slot_guard
        {
            linear_allocator &_allocator;
            bool              committed;
            ~slot_guard(){
                if(!committed)
                    _allocator.deallocate(sizeof(T));
            }//()
        };//[]

        //destroys the elements already built if a multi-element construction throws
        struct clear_guard
        {
            darray &_array;
            bool    committed;
            ~clear_guard(){
                if(!committed)
                    _array._clear();
            }//()
        };//[]


        //builds a value with the same rules as _emplace
        template <typename... ARGS>
        static T _make(ARGS &&...args){
            if constexpr (std::is_constructible<T, ARGS...>::value)
                return T(std::forward<ARGS>(args)...);
            else
                return T{std::forward<ARGS>(args)...};
        }//()


        //doubles the capacity (1 if empty)
        void _grow(){
            const size_t current = capacity();
            expand(current == 0 ? 1 : current);
        }//()


        //builds one element in a new slot: the slot is counted only if the construction succeeds
        template <typename... ARGS>
        T* _emplace(ARGS &&...args){
            void *_slot = m_allocator.allocate(sizeof(T));
            slot_guard guard{m_allocator, false};
            T *_obj = nullptr;
            if constexpr (std::is_constructible<T, ARGS...>::value)
                _obj = ::new(_slot) T(std::forward<ARGS>(args)...);   //parentheses: same meaning as std emplace
            else
                _obj = ::new(_slot) T{std::forward<ARGS>(args)...};   //aggregates (struct vertex{x, y, z})
            guard.committed = true;
            return _obj;
        }//()




        //===================
        //----COPY
        //===================
        void _copy_from(const darray &_a)
        {
            if constexpr (std::is_trivially_copyable<T>::value){
                m_allocator.copy(_a.m_allocator, ALIGNMENT);   //trivial types: bytes copy is a valid copy
            }
            else{
                if(_a.m_allocator.capacity() == 0){            //empty source -> empty destination
                    m_allocator.remove();
                    return;
                }//-

                m_allocator.reserve(_a.m_allocator.capacity(), ALIGNMENT);
                const size_t n = _a.size();
                clear_guard guard{*this, false};
                for(size_t i = 0; i < n; ++i)                  //every element copies its own resources
                    _emplace(_a[i]);
                guard.committed = true;
            }//-
        }//()


        void _reserve_and_init(size_t numof_elements){
            m_allocator.reserve(mem::checked_mul(numof_elements, sizeof(T)), ALIGNMENT);
            clear_guard guard{*this, false};
            for(size_t i = 0; i < numof_elements; ++i)
                _emplace();
            guard.committed = true;
        }//(--)


        void _clear(){
            if constexpr (!std::is_trivially_destructible<T>::value){
                T *_first = reinterpret_cast<T*>(m_allocator.data());
                for(size_t i = size(); i > 0; --i)   //from the last one, never outside the array
                    (_first + (i - 1))->~T();
            }//-
            m_allocator.clear();                     //size back to 0
        }//()


    private:
        linear_allocator m_allocator;
    };//[]





}//{}

#endif //EDERA_DYN_ARRAY_H
