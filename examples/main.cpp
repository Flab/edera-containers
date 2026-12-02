#include <iostream>
#include "edera/hash_table/dyn_hstable.h"
#include "edera/hash_table/sub_hstable.h"
#include "edera/array/sub_array.h"


void foo(const edera::sub_array<float> &_array, const edera::sub_hstable<float> &_tabel){
    for(auto it = _array.begin(); it != _array.end(); ++it){
        printf("%f \n", *it);
    }//-
    printf("\n\n");


    for(const char *_name : {"Nello", "Alberto", "Franco", "Alfredo"}){
        if(const float *_value = _tabel.find(_name))
            printf("%u %f\n", edera::hash_utils::hash_sdbm(_name), *_value);
    }//-

}//()

int main()
{

    edera::blocks_allocator allocator;
    //each block starts aligned: sum the aligned sizes of the blocks
    allocator.reserve(edera::blocks_allocator::aligned_size(edera::sub_array<float>::calculate_array_size(3)) +
                      edera::blocks_allocator::aligned_size(edera::sub_hstable<float>::calculate_table_size(4)));


    edera::sub_array<float> array;
    array.reserve(allocator, 3);
    array.push(1.1);
    array.push(2.2);
    array.push(3.3);



    edera::sub_hstable<float> table;
    table.reserve(allocator, 4);
    table.insert("Fabio", 4.4);
    table.insert("Giuseppe", 5.4);
    table.insert("Antonio", 6.4);
    table.insert("Dario", 7.4);

    array.clear();
    array.push(8.1);
    array.push(9.2);
    array.push(10.3);

    table.clear();
    table.insert("Nello",   11.4);
    table.insert("Alberto", 12.4);
    table.insert("Franco",  13.4);
    table.insert("Alfredo", 14.4);


    allocator.expand(edera::sub_array<float>::calculate_array_size(5));


    foo(array, table);

    return 0;
}//()

