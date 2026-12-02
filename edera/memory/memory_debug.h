//
// Created by Fabio Gagliardi on 02/09/18.
//

#ifndef EDERA_MEMORY_DEBUG_H
#define EDERA_MEMORY_DEBUG_H


#include "edera/memory/memory.h"


namespace edera{

    struct mem_linear_debug
    {
        //----addrress
        uintptr_t address_start  {0};
        uintptr_t address_current{0};
        uintptr_t address_end    {0};
        //----memory
        size_t    memory_used{0};
        size_t    memory_free{0};


                 mem_linear_debug()= default;
        virtual ~mem_linear_debug()= default;


        virtual void log(const char *_log_name);
        virtual void log();
    };//[]


    struct mem_queue_debug : public mem_linear_debug
    {
        uintptr_t address_front{0};

        void log(const char *_log_name) override;
        void log()                     override;
    };//[]
}//{}


#endif //EDERA_MEMORY_DEBUG_H
