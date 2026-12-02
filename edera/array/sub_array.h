//
// Created by Fabio Gagliardi on 04/09/18.
//

#ifndef EDERA_SUB_ARRAY_H
#define EDERA_SUB_ARRAY_H

#include <type_traits>
#include <utility>

#include "edera/allocators/blocks_allocator.h"
#include "edera/memory/relocatable.h"

namespace edera{


    //=====================================================================================
    //  sub_array: array of T in a block of a shared blocks_allocator
    //
    //  one blocks_allocator buffer holds many sub_arrays (and other block containers),
    //  each of its own type: a sub_array is the typed sub-region of that buffer.
    //  It is not a view: it builds and destroys its elements (unlike std::span).
    //  It holds a handle to its block (allocator + offset), not the memory itself.
    //
    //  OWNERSHIP
    //  the memory belongs to the blocks_allocator, which must outlive the array.
    //  sub_array owns only the lifetime of its elements: it destroys them in clear(),
    //  reserve(), set_block(), move assignment and its destructor; it never frees memory.
    //
    //  BLOCK HANDLING
    //  - reserve(): new block of numof_elements, empty; reserve_and_init(): new block,
    //    every element value-initialized (zero for trivial types)
    //  - get_block()/set_block() hand a block over. Two arrays must never hold the same
    //    block with live elements: both would destroy them (caller's responsibility)
    //  - no copy (it would share the block); move is O(1), the source is left empty
    //
    //  CAPACITY
    //  - fixed by the block: push()/emplace() past capacity() abort
    //  - operator[] and at() are bounds checked also in Release
    //
    //  ALLOCATOR EXPAND
    //  - blocks_allocator::expand() keeps the block valid (it stores an offset), but it
    //    moves the buffer: pointers, references and iterators taken before are invalidated
    //  - expand() moves the elements with a byte copy (memcpy): T must be trivially
    //    relocatable, checked at compile time (see edera/memory/relocatable.h)
    //
    //  SIZING THE ALLOCATOR
    //  reserve the sum of blocks_allocator::aligned_size(calculate_array_size(n)).
    //  An over-aligned T (alignof(T) > EDERA_BLOCK_ALIGNMENT, e.g. alignas(32)) gets a
    //  block aligned to alignof(T): reserve alignof(T) extra bytes for the padding.
    //
    //  THREAD SAFETY
    //  - different sub_arrays (different blocks) can be used by different threads at once
    //  - a single sub_array is not thread-safe: protect it with an external lock
    //  - if another thread may call reserve()/expand() on the allocator, hold
    //    allocator.shared_access() around the work on the elements (see blocks_allocator)
    //=====================================================================================
    template <typename T>
    class sub_array
    {
        //blocks_allocator::expand() moves the elements with memcpy: see edera/memory/relocatable.h
        static_assert(is_trivially_relocatable<T>::value, "sub_array: T must be trivially relocatable (specialize edera::is_trivially_relocatable)");

        //blocks_allocator aligns blocks at most to the cache line (its buffer start)
        static_assert(alignof(T) <= EDERA_CACHE_LINE_SIZE, "sub_array: alignof(T) must be <= EDERA_CACHE_LINE_SIZE");

        //default block alignment, raised for over-aligned T (e.g. alignas(32) SIMD types)
        EDERA_STATIC_CONSTEXPR size_t block_alignment = alignof(T) > EDERA_BLOCK_ALIGNMENT ? alignof(T) : EDERA_BLOCK_ALIGNMENT;

    public:

        //bytes needed by numof_elements elements: pass it to blocks_allocator::aligned_size()
        EDERA_STATIC_CONSTEXPR size_t calculate_array_size(size_t numof_elements){
            size_t bytes = 0;
            EDERA_MEM_ASSERT(!__builtin_mul_overflow(numof_elements, sizeof(T), &bytes));   //size overflow
            return bytes;
        }//()


        //contiguous elements: a pointer is a full random access iterator (std algorithms, range-for)
        using iterator       = T*;
        using const_iterator = const T*;




    public:
        //===============
        //----DEFAULT
        //===============
         sub_array()
            :m_block{}
         {}//()
         ~sub_array()
         {clear();}//()



        //====================
        //----CONSTRUCTORS
        //====================
        //no copy: two arrays would own the same block and destroy its elements twice
        sub_array(const sub_array &) = delete;
        //========================
        //----ASSIGN OPERATORS
        //========================
        sub_array &operator=(const sub_array &) = delete;

        //move: O(1), takes the block; the source is left empty, with no block
        sub_array(sub_array &&other)noexcept
            :m_block{other.m_block}
        {
            other.m_block = blocks_allocator::block_info{};
        }//()

        sub_array &operator=(sub_array &&other)noexcept{
            if(this != &other){
                clear();                          //destroy the elements of the old block
                m_block       = other.m_block;
                other.m_block = blocks_allocator::block_info{};
            }//-
            return *this;
        }//()



        explicit sub_array(const blocks_allocator::block_info &block)
            :m_block{block}
        {_check_alignment();}//()


        //========================
        //----INITIALIZE ARRAY
        //========================
        EDERA_CONSTEXPR blocks_allocator::block_info  reserve(blocks_allocator &allocator, size_t numof_elements){
            clear();                              //destroy the elements of the old block
            m_block = allocator.allocate_block(mem::checked_mul(numof_elements, sizeof(T)), block_alignment);
            return m_block;
        }//()




        EDERA_CONSTEXPR void reserve_and_init(blocks_allocator &allocator, size_t numof_elements){
            clear();                              //destroy the elements of the old block
            m_block = allocator.allocate_block(mem::checked_mul(numof_elements, sizeof(T)), block_alignment);
            for(size_t i = 0; i < numof_elements; ++i){
                _emplace();                       //value-initialized: zero for trivial types
            }//-
        }//()




        //========================
        //----BLOCK
        //========================
        EDERA_CONSTEXPR void set_block(const blocks_allocator::block_info &block){
            clear();                              //destroy the elements of the old block
            m_block = block;
            _check_alignment();
        }//()

        EDERA_CONSTEXPR blocks_allocator::block_info get_block(){
            return m_block;
        }//()




        //=================
        //----PUSH DATA
        //=================
        EDERA_CONSTEXPR void push(const T &value){
            _emplace(value);
        }//()

        EDERA_CONSTEXPR void push(T &&value){
            _emplace(std::move(value));
        }//()

        //builds the element in place from the constructor arguments
        template<typename... ARGS>
        EDERA_CONSTEXPR T& emplace(ARGS &&...args){
            return *_emplace(std::forward<ARGS>(args)...);
        }//()





        //===============
        //----GET DATA
        //=================
        EDERA_CONSTEXPR T* data(){
            return _data();
        }//()

        EDERA_CONSTEXPR const T* data()const{
            return _data();
        }//()


        EDERA_CONSTEXPR iterator begin(){
            return _data();
        }//()

        EDERA_CONSTEXPR iterator end(){
            return _data() + m_block.allocs;
        }//()

        EDERA_CONSTEXPR iterator at(size_t index){
            EDERA_MEM_ASSERT(index <= size());   //end() allowed, also in Release
            return _data() + index;
        }//()


        EDERA_CONSTEXPR const_iterator begin()const{
            return _data();
        }//()

        EDERA_CONSTEXPR const_iterator end()const{
            return _data() + m_block.allocs;
        }//()

        EDERA_CONSTEXPR const_iterator at(size_t index)const{
            EDERA_MEM_ASSERT(index <= size());   //end() allowed, also in Release
            return _data() + index;
        }//()


        EDERA_CONSTEXPR T& operator [](size_t index)
        {
            const auto data = _data();           //keep before the check: loop performance
            EDERA_MEM_ASSERT(index < size());    //only live elements, also in Release
            return data[index];
        }//()

        EDERA_CONSTEXPR const T& operator [](size_t index)const
        {
            const auto data = _data();           //keep before the check: loop performance
            EDERA_MEM_ASSERT(index < size());    //only live elements, also in Release
            return data[index];
        }//()





        //==================
        //----CLEAR DATA
        //==================
        //destroys the last element; nothing on an empty array
        EDERA_CONSTEXPR void pop(){
            if(m_block.allocs > 0){
                _data()[m_block.allocs - 1].~T();
                --m_block.allocs;
            }//-
        }//()

        EDERA_CONSTEXPR void clear(){
            T *data = _data();
            for(size_t i = 0; i < m_block.allocs; ++i){
                data[i].~T();
            }//-
            m_block.allocs = 0;
        }//()




        //============
        //----INFO
        //============
        EDERA_CONSTEXPR size_t capacity()const
        {
            return m_block.capacity / sizeof(T);
        }//()

        EDERA_CONSTEXPR size_t capacity_byte()const{
            return m_block.capacity;
        }//()

        EDERA_CONSTEXPR size_t size()const
        {
            return m_block.allocs;
        }//()

        EDERA_CONSTEXPR bool empty()const{
            return m_block.allocs == 0;
        }//()

        EDERA_CONSTEXPR bool full()const{
            return size() == capacity();
        }//()




    private:
        //a block given from outside must be aligned for T
        void _check_alignment()const{
            EDERA_MEM_ASSERT(m_block.is_empty() || reinterpret_cast<uintptr_t>(m_block.data()) % alignof(T) == 0);
        }//()

        //nullptr for a block never allocated: begin() == end() on an empty array, no assert
        EDERA_CONSTEXPR T* _data(){
            return m_block.is_empty() ? nullptr : reinterpret_cast<T *>(m_block.data());
        }//()

        EDERA_CONSTEXPR const T* _data()const{
            return m_block.is_empty() ? nullptr : reinterpret_cast<const T *>(m_block.data());
        }//()

        //builds in the first free slot; counted only once built: a throwing ctor leaves size unchanged
        template<typename... ARGS>
        EDERA_CONSTEXPR T* _emplace(ARGS &&...args){
            EDERA_MEM_ASSERT(size() < capacity());   //a whole element must fit
            void *_slot = _data() + m_block.allocs;
            T *obj = nullptr;
            if constexpr (std::is_constructible<T, ARGS...>::value)
                obj = ::new(_slot) T(std::forward<ARGS>(args)...);   //parentheses: same meaning as std emplace
            else
                obj = ::new(_slot) T{std::forward<ARGS>(args)...};   //aggregates (struct vertex{x, y, z})
            ++m_block.allocs;
            return obj;
        }//()

    private:
        blocks_allocator::block_info m_block;
    };//[]


}//{}

#endif //EDERA_SUB_ARRAY_H
