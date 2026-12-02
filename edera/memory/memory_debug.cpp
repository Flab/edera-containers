//
// Created by Fabio Gagliardi on 02/09/18.
//

#include "edera/memory/memory_debug.h"



namespace edera{



    void mem_linear_debug::log(const char *_log_name)
    {
        FILE *_fp = std::fopen(_log_name, "w");
        if(!_fp){
            std::fprintf(stderr, EDERA_STRING_COLOR_RED("mem_linear_debug: cannot open log file '%s'\n"), _log_name);
            return;
        }//-
        std::fprintf(_fp, "ADDRESSES\n");
        std::fprintf(_fp, "\tstart:   %" PRIuPTR "\n", address_start);
        std::fprintf(_fp, "\tcurrent: %" PRIuPTR "\n", address_current);
        std::fprintf(_fp, "\tend:     %" PRIuPTR "\n", address_end);
        std::fprintf(_fp, "MEMORY\n");
        std::fprintf(_fp, "\tbytes used: %zu\n", memory_used);
        std::fprintf(_fp, "\tbytes free: %zu\n", memory_free);
        std::fclose(_fp);
    }//()

    void mem_linear_debug::log()
    {
        std::printf(
                EDERA_STRING_COLOR_YELLOW("----ALLOCATION INFO----\n")
                EDERA_STRING_COLOR_GREEN("\tstart:   %" PRIuPTR "\n")
                EDERA_STRING_COLOR_GREEN("\tcurrent: %" PRIuPTR "\n")
                EDERA_STRING_COLOR_GREEN("\tend:     %" PRIuPTR "\n")
                EDERA_STRING_COLOR_YELLOW("-----------------------\n")
                EDERA_STRING_COLOR_GREEN("\tbytes used: %zu\n")
                EDERA_STRING_COLOR_GREEN("\tbytes free: %zu\n")
                EDERA_STRING_COLOR_YELLOW("-----------------------\n"),
                address_start,
                address_current,
                address_end,
                memory_used,
                memory_free);
    }//()






    void mem_queue_debug::log(const char *_log_name)
    {
        FILE *_fp = std::fopen(_log_name, "w");
        if(!_fp){
            std::fprintf(stderr, EDERA_STRING_COLOR_RED("mem_queue_debug: cannot open log file '%s'\n"), _log_name);
            return;
        }//-
        std::fprintf(_fp, "ADDRESSES\n");
        std::fprintf(_fp, "\tstart:   %" PRIuPTR "\n", address_start);
        std::fprintf(_fp, "\tcurrent: %" PRIuPTR "\n", address_current);
        std::fprintf(_fp, "\tfront:   %" PRIuPTR "\n", address_front);
        std::fprintf(_fp, "\tend:     %" PRIuPTR "\n", address_end);
        std::fprintf(_fp, "MEMORY\n");
        std::fprintf(_fp, "\tbytes used: %zu\n", memory_used);
        std::fprintf(_fp, "\tbytes free: %zu\n", memory_free);
        std::fclose(_fp);
    }//()

    void mem_queue_debug::log()
    {
        std::printf(
                EDERA_STRING_COLOR_YELLOW("----ALLOCATION INFO----\n")
                EDERA_STRING_COLOR_GREEN("\tstart:   %" PRIuPTR "\n")
                EDERA_STRING_COLOR_GREEN("\tcurrent: %" PRIuPTR "\n")
                EDERA_STRING_COLOR_GREEN("\tfront:   %" PRIuPTR "\n")
                EDERA_STRING_COLOR_GREEN("\tend:     %" PRIuPTR "\n")
                EDERA_STRING_COLOR_YELLOW("-----------------------\n")
                EDERA_STRING_COLOR_GREEN("\tbytes used: %zu\n")
                EDERA_STRING_COLOR_GREEN("\tbytes free: %zu\n")
                EDERA_STRING_COLOR_YELLOW("-----------------------\n"),
                address_start,
                address_current,
                address_front,
                address_end,
                memory_used,
                memory_free);
    }//()




}//{}
