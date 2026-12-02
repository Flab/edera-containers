//
// Created by Fabio Gagliardi on 02/09/18.
//

#ifndef EDERA_QUEUE_ALLOCATOR_H
#define EDERA_QUEUE_ALLOCATOR_H


#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"



namespace edera{

    //=====================================================================================
    //  THREAD SAFETY: not thread-safe. The allocator is owned by one container:
    //  protect the container (and so its allocator) with an external lock if it is shared.
    //=====================================================================================
    class queue_allocator
    {
    public:
        //===============
        //----DEFAULT
        //===============
        EDERA_CONSTEXPR queue_allocator()
                :m_ptr_data{nullptr}
                ,m_ptr_current{nullptr}
                ,m_ptr_front{nullptr}
                ,m_ptr_end{nullptr}
        {}//()

        ~queue_allocator(){
            _remove();
        }//()




        //====================
        //----CONSTRUCTORS
        //====================
        queue_allocator(const queue_allocator &_allocator, size_t align)
                :m_ptr_data{nullptr}
                ,m_ptr_current{nullptr}
                ,m_ptr_front{nullptr}
                ,m_ptr_end{nullptr}
        {
            _copy(_allocator, align);
        }//()

        queue_allocator(queue_allocator &&_allocator)noexcept
                :m_ptr_data{nullptr}
                ,m_ptr_current{nullptr}
                ,m_ptr_front{nullptr}
                ,m_ptr_end{nullptr}
        {
            _move_from(std::move(_allocator));
        }//()



        void copy(const queue_allocator &_allocator, size_t align ){
            _copy(_allocator, align);
        }//()

        void move_from(queue_allocator &&_allocator)noexcept {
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
        EDERA_INLINE size_t capacity  ()const {
            return size_t(mem::uintptr_distance(m_ptr_data, m_ptr_end));
        }//()
        EDERA_INLINE size_t used_space()const {
            return size_t(mem::uintptr_distance(m_ptr_front, m_ptr_current));
        }//()

        EDERA_INLINE bool   empty ()const {
            return mem::ptr_isequal(m_ptr_front, m_ptr_current);
        }//()
        EDERA_INLINE bool   full  ()const {
            return mem::ptr_isequal(m_ptr_current, m_ptr_end);
        }//()




        //================
        //----GET DATA
        //================
        EDERA_CONSTEXPR void* data(){
            return m_ptr_front;
        }//()

        EDERA_CONSTEXPR const void * data()const {
            return m_ptr_front;
        }//()




        //==================
        //----CLEAR DATA
        //==================
        EDERA_CONSTEXPR void clear(){
            m_ptr_current = m_ptr_data; m_ptr_front = m_ptr_data;
        }//()

        EDERA_INLINE    void reset(){
            _remove();
        }//()






        //=======================
        //----DATA ALLOCATION
        //=======================
        void* allocate(size_t size)EDERA_RETURN_NONULL
        {
            EDERA_MEM_ASSERT(m_ptr_data != nullptr);
            EDERA_MEM_ASSERT(size <= capacity() - mem::uintptr_distance(m_ptr_data, m_ptr_current));   //no addition: cannot overflow


            void *_address = m_ptr_current;
            m_ptr_current = mem::ptr_offset_forward(_address, size);


            return _address;
        }//()

        void deallocate(size_t size)
        {
            if(!mem::ptr_isequal(m_ptr_front, m_ptr_current)){
                EDERA_MEM_ASSERT(size <= used_space());
                void *_address = m_ptr_front;
                m_ptr_front = mem::ptr_offset_forward(_address, size);

                if(mem::ptr_isequal(m_ptr_front, m_ptr_current)){   //queue emptied: reuse the buffer from the start
                    m_ptr_front   = m_ptr_data;
                    m_ptr_current = m_ptr_data;
                }//-
            }///-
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
            m_ptr_front   = m_ptr_data;
            m_ptr_end     = mem::ptr_offset_forward(m_ptr_data, size);
        }//()

        EDERA_INLINE void _remove()
        {
            if(m_ptr_data){
                mem::deallocate_align(m_ptr_data);
                m_ptr_data    = nullptr;
                m_ptr_current = nullptr;
                m_ptr_front   = nullptr;
                m_ptr_end     = nullptr;
            }//-
        }//()



        //===================
        //----COPY & MOVE
        //===================
        EDERA_INLINE void _copy(const queue_allocator &_src, size_t align)
        {
            if(&_src == this)                //self copy: nothing to do
                return;

            if(_src.m_ptr_data == nullptr){   //empty source -> empty destination
                _remove();
                return;
            }//-

            size_t sizeof_allocation = _src.capacity();
            size_t crnt_offset       = size_t(mem::uintptr_distance(_src.m_ptr_data, _src.m_ptr_current));
            size_t front_offset      = size_t(mem::uintptr_distance(_src.m_ptr_data, _src.m_ptr_front));

            _reserve(sizeof_allocation, align);
            std::memcpy(m_ptr_data, _src.m_ptr_data, sizeof_allocation);

            m_ptr_current = mem::ptr_offset_forward(m_ptr_current, crnt_offset);
            m_ptr_front   = mem::ptr_offset_forward(m_ptr_front,   front_offset);
        }//()




        EDERA_INLINE void _move_from(queue_allocator &&_src)
        {
            if(&_src == this)   //self move: nothing to do
                return;

            _remove();   //an empty source leaves this allocator empty

            m_ptr_data    = _src.m_ptr_data;
            m_ptr_current = _src.m_ptr_current;
            m_ptr_front   = _src.m_ptr_front;
            m_ptr_end     = _src.m_ptr_end;

            _src.m_ptr_data     = nullptr;
            _src.m_ptr_current  = nullptr;
            _src.m_ptr_front    = nullptr;
            _src.m_ptr_end      = nullptr;
        }//()




    private:
        void *m_ptr_data;
        void *m_ptr_current;
        void *m_ptr_front;
        void *m_ptr_end;
    };//[]

}//{}



#endif //EDERA_QUEUE_ALLOCATOR_H
