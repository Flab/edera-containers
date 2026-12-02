//
// Created by Fabio Gagliardi on 02/09/18.
//

#include "edera/allocators/blocks_allocator.h"


namespace edera{



    //========================
    //----MEMORY LOG
    //========================
    void blocks_allocator::_log(mem_linear_debug &_db)const
    {
        _db.address_start   = uintptr_t(m_ptr_data);
        _db.address_current = uintptr_t(m_ptr_current);
        _db.address_end     = uintptr_t(m_ptr_end);
        _db.memory_used     = _db.address_current - _db.address_start;
        _db.memory_free     = ((_db.address_end  - _db.address_start) - _db.memory_used);
    }//()

    void blocks_allocator::memory_log()
    {
        mem_linear_debug db;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            _log(db);
        }
        db.log();
    }//()


    void blocks_allocator::memory_log(const char *_file)
    {
        mem_linear_debug db;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            _log(db);
        }
        db.log(_file);
    }//()




    //========================
    //----RESERVE & EXPAND
    //========================
    void blocks_allocator::_reserve(size_t size)
    {
        _remove();   //reserve restarts from scratch: use expand() to keep the data
        m_ptr_data    = mem::allocate_align(size, EDERA_CACHE_LINE_SIZE);
        m_ptr_current = m_ptr_data;
        m_ptr_end     = mem::ptr_offset_forward(m_ptr_data, size);
    }//()

    void blocks_allocator::reserve(size_t size)
    {
        std::scoped_lock lock(m_access, m_mutex);   //waits for every shared_access() holder
        _reserve(size);
    }//()

    void blocks_allocator::expand(size_t size)
    {
        std::scoped_lock lock(m_access, m_mutex);   //waits for every shared_access() holder
        if(m_ptr_data){
            size_t capacity              = _capacity();
            size_t reserved              = _offset();
            size_t sizeof_new_allocation = mem::checked_add(capacity, size);

            void *_data = mem::allocate_align(sizeof_new_allocation, EDERA_CACHE_LINE_SIZE);
            std::memcpy(_data, m_ptr_data, reserved);
            _remove();

            m_ptr_data    = _data;
            m_ptr_current = mem::ptr_offset_forward(m_ptr_data, reserved);
            m_ptr_end     = mem::ptr_offset_forward(m_ptr_data, sizeof_new_allocation);
        }//-
        else{
            _reserve(size);   //no memory yet: expanding means reserving
        }//-
    }//()




    //========================
    //----ALLOCATE BLOCK
    //========================
    blocks_allocator::block_info blocks_allocator::allocate_block(size_t size, size_t align)
    {
        std::lock_guard<std::mutex> lock(m_mutex);

        EDERA_MEM_ASSERT(m_ptr_data != nullptr);
        EDERA_MEM_ASSERT(align > 0 && (align & (align - 1)) == 0);   //power of 2
        EDERA_MEM_ASSERT(align <= EDERA_CACHE_LINE_SIZE);            //the buffer itself is cache line aligned

        //the buffer start is cache line aligned: an aligned offset gives an aligned address
        size_t block_offset = mem::checked_add(_offset(), align - 1) & ~(align - 1);
        EDERA_MEM_ASSERT(block_offset <= _capacity());
        EDERA_MEM_ASSERT(size <= _capacity() - block_offset);   //no addition: cannot overflow

        block_info  current_block;
        current_block._allocator  = this;
        current_block.capacity    = size;
        current_block.offset      = block_offset;

        m_ptr_current = mem::ptr_offset_forward(m_ptr_data, block_offset + size);

        return current_block;
    }//()




}//{}
