//
// Created by Fabio Gagliardi on 02/09/18.
//

#ifndef EDERA_LINEAR_ALLOCATOR_H
#define EDERA_LINEAR_ALLOCATOR_H

#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"

namespace edera{

    //=====================================================================================
    //  THREAD SAFETY: not thread-safe. The allocator is owned by one container:
    //  protect the container (and so its allocator) with an external lock if it is shared.
    //=====================================================================================
    class linear_allocator
    {
    public:
        //===============
        //----DEFAULT
        //===============
        EDERA_CONSTEXPR linear_allocator()
            :m_ptr_data{nullptr}
            ,m_ptr_current{nullptr}
            ,m_ptr_end{nullptr}
        {}//()

        ~linear_allocator(){
            _remove();
        }//()




        //====================
        //----CONSTRUCTORS
        //====================
        linear_allocator(const linear_allocator &_allocator, size_t align)
            :m_ptr_data{nullptr}
            ,m_ptr_current{nullptr}
            ,m_ptr_end{nullptr}
        {
            _copy(_allocator, align);
        }//()

        linear_allocator(linear_allocator &&_allocator)noexcept
            :m_ptr_data{nullptr}
            ,m_ptr_current{nullptr}
            ,m_ptr_end{nullptr}
        {
            _move_from(std::move(_allocator));
        }//()




        void copy(const linear_allocator &_allocator, size_t align )
        {
            _copy(_allocator, align);
        }//()

        void move_from(linear_allocator &&_allocator)noexcept {
            _move_from(std::move(_allocator));
        }//()




        //=============================
        //----RAW MEMORY ALLOCATION
        //=============================
        EDERA_INLINE void reserve(size_t size, size_t align){
            _reserve(size, align);
        }//()





        //===================
        //----MEMORY INFO
        //===================
        EDERA_INLINE size_t capacity()const {
            return size_t(mem::uintptr_distance(m_ptr_data, m_ptr_end));
        }//()
        EDERA_INLINE size_t current_offset()const {
            return size_t(mem::uintptr_distance(m_ptr_data, m_ptr_current));
        }//()

        EDERA_INLINE bool empty()const {
            return mem::ptr_isequal(m_ptr_current, m_ptr_data);
        }//()
        EDERA_INLINE bool full()const {
            return mem::ptr_isequal(m_ptr_current, m_ptr_end);
        }//()




        //================
        //----GET DATA
        //================
        EDERA_CONSTEXPR void* data() {
            return m_ptr_data;
        }//()
        EDERA_CONSTEXPR const void * data()const {
            return m_ptr_data;
        }//()


        EDERA_INLINE void* data(size_t offset){
            return mem::ptr_offset_forward(m_ptr_data, offset);
        }//()
        EDERA_INLINE const void*  data(size_t offset)const {
            return mem::ptr_offset_forward(m_ptr_data, offset);
        }//()


        EDERA_CONSTEXPR void* current() {
            return m_ptr_current;
        }//()
        EDERA_CONSTEXPR const void* current()const {
            return m_ptr_current;
        }//()




        //==================
        //----CLEAR DATA
        //==================
        EDERA_CONSTEXPR void clear(){
            m_ptr_current = m_ptr_data;
        }//()
        EDERA_INLINE    void remove(){
            _remove();
        }//()




        //=======================
        //----DATA ALLOCATION
        //=======================
        void* allocate(size_t size)EDERA_RETURN_NONULL
        {
            EDERA_MEM_ASSERT(m_ptr_data != nullptr);
            EDERA_MEM_ASSERT(size <= capacity() - current_offset());   //no addition: cannot overflow

            void *_address = m_ptr_current;
            m_ptr_current = mem::ptr_offset_forward(_address, size);

            return _address;
        }//()

        //like allocate(size), but the address is first rounded up to align (padding bytes are skipped)
        void* allocate(size_t size, size_t align)EDERA_RETURN_NONULL
        {
            EDERA_MEM_ASSERT(m_ptr_data != nullptr);
            EDERA_MEM_ASSERT(align > 0 && (align & (align - 1)) == 0);   //power of 2

            //align the address itself: no assumption on the buffer alignment
            const uintptr_t address        = reinterpret_cast<uintptr_t>(m_ptr_current);
            const size_t    padding        = size_t((align - (address & (align - 1))) & (align - 1));
            EDERA_MEM_ASSERT(padding <= capacity() - current_offset());
            const size_t    aligned_offset = current_offset() + padding;
            EDERA_MEM_ASSERT(size <= capacity() - aligned_offset);   //no addition: cannot overflow

            void *_address = mem::ptr_offset_forward(m_ptr_data, aligned_offset);
            m_ptr_current  = mem::ptr_offset_forward(_address, size);

            return _address;
        }//()

        void deallocate(size_t size)
        {
            if(!mem::ptr_isequal(m_ptr_current, m_ptr_data)){
                EDERA_MEM_ASSERT(size <= current_offset());
                void *_address = m_ptr_current;
                m_ptr_current = mem::ptr_offset_backward(_address, size);
            }//-
        }//()




        //=====================
        //----EXPAND MEMORY
        //=====================
        void expand(size_t size, size_t align)
        {
            if(m_ptr_data){
                size_t  capacity                =  size_t(mem::uintptr_distance(m_ptr_data, m_ptr_end));
                size_t  reserved                =  size_t(mem::uintptr_distance(m_ptr_data, m_ptr_current));
                size_t  sizeof_new_allocation   =  mem::checked_add(capacity, size);

                void *_data = mem::allocate_align(sizeof_new_allocation, align);
                std::memcpy(_data, m_ptr_data, reserved);
                _remove();

                m_ptr_data    = _data;
                m_ptr_current = mem::ptr_offset_forward(m_ptr_data, reserved);
                m_ptr_end     = mem::ptr_offset_forward(m_ptr_data, sizeof_new_allocation);
            }//-
            else{
                _reserve(size, align);
            }//-
        }//()




        //================
        //----DATA LOG
        //================
        void memory_log();
        void memory_log(const char *_file);





    private:
        //========================
        //----RESERVE & REMOVE
        //========================
        EDERA_INLINE void _reserve(size_t size, size_t align)
        {
            _remove();
            m_ptr_data    = mem::allocate_align(size, align);
            m_ptr_current = m_ptr_data;
            m_ptr_end     = mem::ptr_offset_forward(m_ptr_data, size);
        }//()

        void _remove()
        {
            if (m_ptr_data){
                mem::deallocate_align(m_ptr_data);
                m_ptr_data    = nullptr;
                m_ptr_current = nullptr;
                m_ptr_end     = nullptr;
            }//-
        }//()





        //===================
        //----COPY & MOVE
        //===================
        EDERA_INLINE void _copy(const linear_allocator  &_src, size_t align)
        {
            if(&_src == this)                //self copy: nothing to do
                return;

            if(_src.m_ptr_data == nullptr){   //empty source -> empty destination
                _remove();
                return;
            }//-

            size_t sizeof_allocation = _src.capacity();
            size_t crnt_offset       = _src.current_offset();

            _reserve(sizeof_allocation, align);
            std::memcpy(m_ptr_data, _src.m_ptr_data, sizeof_allocation);

            m_ptr_current = mem::ptr_offset_forward(m_ptr_current, crnt_offset);
        }//()

        EDERA_INLINE void _move_from(linear_allocator  &&_src)
        {
            if(&_src == this)   //self move: nothing to do
                return;

            _remove();   //an empty source leaves this allocator empty

            m_ptr_data    = _src.m_ptr_data;
            m_ptr_current = _src.m_ptr_current;
            m_ptr_end     = _src.m_ptr_end;

            _src.m_ptr_data     = nullptr;
            _src.m_ptr_current  = nullptr;
            _src.m_ptr_end      = nullptr;
        }//()




    private:
        void *m_ptr_data;
        void *m_ptr_current;
        void *m_ptr_end;
    };//[]

}//{}


#endif //EDERA_LINEAR_ALLOCATOR_H
