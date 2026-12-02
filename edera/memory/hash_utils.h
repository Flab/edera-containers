//
// Created by Fabio Gagliardi on 07/09/18.
//

#ifndef EDERA_HASH_UTILS_H
#define EDERA_HASH_UTILS_H


#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"


namespace edera{


    //============================
    //----HASH TABLE UTILITIES
    //============================


    struct hash_utils
    {
        EDERA_STATIC_CONSTEXPR bool is_prime(uint32_t val){
            if(val < uint32_t(2))
                return false;
            for(uint64_t i = uint64_t(2);  (i * i) <= val; ++i) {   //64 bit: i * i fits for every uint32_t val
                if ((val % i) == 0)
                    return false;
            }//-
            return true;
        }//()

        //first prime >= val; val must be <= 4294967291 (largest uint32_t prime), past it there is none
        EDERA_STATIC_CONSTEXPR uint32_t offset_to_prime_num(uint32_t val){
            EDERA_MEM_ASSERT(val <= uint32_t(4294967291u));
            if(is_prime(val))
                return val;
            else{
                uint32_t  i = val;
                while(!is_prime(i))
                    ++i;
                return i;
            }//-
        }//()

        //http://www.cse.yorku.ca/~oz/hash.html
        EDERA_STATIC_CONSTEXPR uint32_t hash_sdbm(const char *_str){
            uint32_t hs = 0;
            unsigned char ch = 0;   //unsigned: same hash on every platform (char is signed on x86, unsigned on ARM)
            while( (ch = static_cast<unsigned char>(*_str++)) )
                hs = uint32_t(ch) + (hs << uint32_t(6)) + (hs << uint32_t(16)) - hs;
            return hs ? hs : uint32_t(1);   //0 is reserved as the empty-slot key
        }//()
    };//[]

}//{}


#endif //EDERA_HASH_UTILS_H
