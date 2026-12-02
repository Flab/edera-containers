//
// Created by Fabio Gagliardi on 02/09/18.
//

#include "edera/allocators/queue_allocator.h"




namespace edera{



    //========================
    //----MEMORY LOG
    //========================
    void queue_allocator::memory_log()
    {
        mem_queue_debug db;
        db.address_start = uintptr_t(m_ptr_data);
        db.address_current = uintptr_t(m_ptr_current);
        db.address_front = uintptr_t(m_ptr_front);
        db.address_end = uintptr_t(m_ptr_end);
        db.memory_used = db.address_current - db.address_front;
        db.memory_free = db.address_end - db.address_current;   //space before front is not reusable until the queue empties
        db.log();
    }//()


    void queue_allocator::memory_log(const char *_file)
    {
        mem_queue_debug db;
        db.address_start = uintptr_t(m_ptr_data);
        db.address_current = uintptr_t(m_ptr_current);
        db.address_front = uintptr_t(m_ptr_front);
        db.address_end = uintptr_t(m_ptr_end);
        db.memory_used = db.address_current - db.address_front;
        db.memory_free = db.address_end - db.address_current;   //space before front is not reusable until the queue empties
        db.log(_file);
    }//()



}//{}