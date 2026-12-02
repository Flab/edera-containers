//
// Created by Fabio Gagliardi on 03/09/18.
//

#ifndef EDERA_BIT_ARRAY_H
#define EDERA_BIT_ARRAY_H

#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"

namespace edera{


    //=====================================================================================
    //  bit_array: N bits packed in ceil(N / 8) bytes inside the object (no allocation)
    //
    //  LAYOUT
    //  - bit i lives in byte i / 8; bit 0 is the most significant bit of byte 0
    //  - set_byte(i, v) writes 8 bits at once: byte i holds bits 8*i .. 8*i+7
    //  - bits past N in the last byte are always off: == compares only the N real bits
    //
    //  CHECKS
    //  - every index (bit or byte) is bounds checked also in Release
    //  - the whole API is constexpr: a bit_array can be built at compile time
    //
    //  THREAD SAFETY: not thread-safe. Writing one bit rewrites its whole byte: two
    //  threads can work at the same time only on bits of different bytes; bits of the
    //  same byte need an external lock even when the bits are different.
    //=====================================================================================
    template <size_t N>
    class bit_array
    {
        static_assert(N > 0, "bit_array: N must be greater than 0");   //no zero-length storage

    public:
        static constexpr size_t k_byte_bits = 8;
        static constexpr size_t k_bytes     = (N + k_byte_bits - 1) / k_byte_bits;   //bytes holding N bits



    public:
        EDERA_CONSTEXPR bit_array()
            :m_data{}
        {
        }//()
        ~bit_array()=default;



        //=======================
        //----ALLOCATION INFO
        //=======================
        EDERA_CONSTEXPR size_t size()const{
            return N;
        }//()



        EDERA_CONSTEXPR void fill(){
            for(size_t i = 0; i < k_bytes; ++i)
                m_data[i] = 0xff;
            m_data[k_bytes - 1] = k_last_mask;   //bits past N stay off
        }//()


        //bit 0 of the array is the most significant bit of byte 0
        EDERA_CONSTEXPR void set_byte(size_t position, uint8_t value){
            EDERA_MEM_ASSERT(k_bytes > position);   //position is a byte index, also in Release
            if(position == k_bytes - 1)
                value &= k_last_mask;               //bits past N stay off
            m_data[position] = value;
        }//()


        EDERA_CONSTEXPR void set_bit(size_t position){
            EDERA_MEM_ASSERT(N > position);   //also in Release
            m_data[_byte_of(position)] |= _mask_of(position);
        }//()


        EDERA_CONSTEXPR bool operator[](size_t position)const{
            EDERA_MEM_ASSERT(N > position);   //also in Release
            return (m_data[_byte_of(position)] >> (k_byte_bits - 1 - position % k_byte_bits)) & 1u;
        }//()



        EDERA_CONSTEXPR void clear_bit(size_t position){
            EDERA_MEM_ASSERT(N > position);   //also in Release
            m_data[_byte_of(position)] &= uint8_t(~_mask_of(position));   //only this bit off
        }//()




        EDERA_CONSTEXPR void clear(){
            for(size_t i = 0; i < k_bytes; ++i)
                m_data[i] = 0;
        }//()



        EDERA_CONSTEXPR bool operator ==(const bit_array<N> &_array)const{
            for(size_t i = 0; i < k_bytes; ++i)
                if(m_data[i] != _array.m_data[i])
                    return false;
            return true;
        }//()

        EDERA_CONSTEXPR bool operator !=(const bit_array<N> &_array)const{
            return !(*this == _array);
        }//()



    private:
        //valid bits of the last byte, from the most significant one
        static constexpr uint8_t k_last_mask = uint8_t(0xff << (k_bytes * k_byte_bits - N));

        static EDERA_CONSTEXPR size_t _byte_of(size_t position){
            return position / k_byte_bits;
        }//()

        static EDERA_CONSTEXPR uint8_t _mask_of(size_t position){
            return uint8_t(0x80u >> (position % k_byte_bits));
        }//()



    private:
        uint8_t m_data[k_bytes];
    };//[]


}//{}





#endif //EDERA_BIT_ARRAY_H
