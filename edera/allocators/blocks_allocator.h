//
// Created by Fabio Gagliardi on 02/09/18.
//

#ifndef EDERA_BLOCKS_ALLOCATOR_H
#define EDERA_BLOCKS_ALLOCATOR_H

#include <mutex>
#include <shared_mutex>

#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"



namespace edera{

    //default block alignment: enough for any fundamental type
    #ifndef EDERA_BLOCK_ALIGNMENT
    #define EDERA_BLOCK_ALIGNMENT alignof(std::max_align_t)
    #endif



    //=====================================================================================
    //  blocks_allocator: one buffer shared by many containers, each one owns a block
    //
    //  LIFETIME RULES
    //  - the allocator must outlive every container that uses its blocks
    //  - reserve() restarts from scratch: blocks allocated before are no longer valid
    //    (choosing reserve() or expand() is the caller's responsibility)
    //  - expand() keeps the blocks valid (they store offsets), but it moves the buffer:
    //    raw pointers and iterators taken before expand() are invalidated, like std::vector
    //
    //  THREAD SAFETY
    //  - reserve(), expand(), allocate_block(), capacity(), offset() and memory_log() are thread-safe:
    //    containers on different threads can allocate blocks from the same allocator
    //  - block data access (block_info::data(), data(offset)) is not locked, so it stays fast.
    //    reserve() and expand() move or free the buffer: threads that access block data while
    //    another thread may call them hold shared_access() around their work (one lock per
    //    batch, e.g. a system update, not per element):
    //        { auto guard = allocator.shared_access();  ...work on the containers... }
    //    many threads can hold it at once; reserve()/expand() wait until all release it
    //  - never call reserve()/expand() while holding shared_access() on the same thread: deadlock
    //  - allocate_block() may be called while holding shared_access() (it does not move the buffer)
    //  - different blocks can be used by different threads; a single block (and the container
    //    that owns it) is not thread-safe: protect it with an external lock
    //=====================================================================================
    class blocks_allocator
    {
    public:
        struct block_info
        {

            blocks_allocator *_allocator {nullptr};
            size_t           capacity    {0};
            size_t           offset      {0};
            size_t           allocs      {0};

            block_info()=default;
            ~block_info()=default;

            block_info(const block_info &_b)=default;
            block_info& operator=(const block_info &_b)=default;

            bool is_empty()const{
                return capacity == 0;
            }//()

            void* data(){
                EDERA_MEM_ASSERT(_allocator != nullptr);   //block never allocated
                return _allocator->data(offset);
            }//()

            const void* data()const{
                EDERA_MEM_ASSERT(_allocator != nullptr);
                return _allocator->data(offset);
            }//()
        };//[]


    public:
        //===============
        //----DEFAULT
        //===============
        blocks_allocator()
            :m_ptr_data    {nullptr}
            ,m_ptr_current {nullptr}
            ,m_ptr_end     {nullptr}
        {}//()


        ~blocks_allocator()
        {
            _remove();
        }//()




        //====================
        //----COPY|MOVE
        //====================
        blocks_allocator(const blocks_allocator &) = delete;
        blocks_allocator(blocks_allocator      &&) = delete;

        //========================
        //----ASSIGN OPERATORS
        //========================
        blocks_allocator& operator =(const blocks_allocator &) = delete;
        blocks_allocator& operator =(blocks_allocator      &&) = delete;







        //===================
        //----MEMORY INFO
        //===================
        size_t capacity()const{
            std::lock_guard<std::mutex> lock(m_mutex);
            return _capacity();
        }//()

        size_t offset()const{
            std::lock_guard<std::mutex> lock(m_mutex);
            return _offset();
        }//()




        //==================
        //----DATA ACCESS
        //==================
        //shared lock: blocks the buffer in place (no reserve/expand) while the guard lives
        [[nodiscard]] std::shared_lock<std::shared_mutex> shared_access()const{
            return std::shared_lock<std::shared_mutex>(m_access);
        }//()




        //================
        //----GET BLOCK
        //================


        EDERA_INLINE void* data(size_t offset)
        {
            return mem::ptr_offset_forward(m_ptr_data, offset);
        }//()

        EDERA_INLINE const void*  data(size_t offset)const
        {
            return mem::ptr_offset_forward(m_ptr_data, offset);
        }//()




        //=============================
        //----RAW MEMORY ALLOCATION
        //=============================
         void       reserve       (size_t size);
         void       expand        (size_t size);
         block_info allocate_block(size_t size, size_t align = EDERA_BLOCK_ALIGNMENT);

        //size of a block rounded up to align: summing these sizes gives the exact reserve() size
        EDERA_STATIC_CONSTEXPR size_t aligned_size(size_t size, size_t align = EDERA_BLOCK_ALIGNMENT){
            return (size + (align - 1)) & ~(align - 1);
        }//()




        //==================
        //----MEMORY LOG
        //==================
         void memory_log();
         void memory_log(const char *_file);


    private:
        //----unlocked helpers: called with m_mutex already held
        size_t _capacity()const{
            return mem::uintptr_distance(m_ptr_data, m_ptr_end);
        }//()

        size_t _offset()const{
            return mem::uintptr_distance(m_ptr_data, m_ptr_current);
        }//()

        void _reserve(size_t size);
        void _log(mem_linear_debug &_db)const;

        void _remove()
        {
            if(m_ptr_data){
                mem::deallocate_align(m_ptr_data);
                m_ptr_data    = nullptr;
                m_ptr_current = nullptr;
                m_ptr_end     = nullptr;
            }//-
        }//()


    private:
        void   *m_ptr_data;
        void   *m_ptr_current;
        void   *m_ptr_end;
        mutable std::mutex        m_mutex;    //guards the allocation state, not the block data
        mutable std::shared_mutex m_access;   //exclusive in reserve/expand, shared in shared_access()
    };//[]


}//{}



#endif //EDERA_BLOCKS_ALLOCATOR_H
