//
// Created by Fabio Gagliardi on 02/09/18.
//

#include "edera/allocators/linear_allocator.h"




namespace edera{



    //========================
    //----MEMORY LOG
    //========================
    void linear_allocator::memory_log()
    {
        mem_linear_debug db;
        db.address_start   = uintptr_t(m_ptr_data);
        db.address_current = uintptr_t(m_ptr_current);
        db.address_end     = uintptr_t(m_ptr_end);
        db.memory_used     = db.address_current - db.address_start;
        db.memory_free     = ((db.address_end  - db.address_start) - db.memory_used);
        db.log();
    }//()


    void linear_allocator::memory_log(const char *_file)
    {
        mem_linear_debug db;
        db.address_start   = uintptr_t(m_ptr_data);
        db.address_current = uintptr_t(m_ptr_current);
        db.address_end     = uintptr_t(m_ptr_end);
        db.memory_used     = db.address_current - db.address_start;
        db.memory_free     = ((db.address_end  - db.address_start) - db.memory_used);
        db.log(_file);
    }//()


}//{}
