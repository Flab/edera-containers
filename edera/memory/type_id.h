//
// edera - compile-time type identifier without RTTI
//

#ifndef EDERA_TYPE_ID_H
#define EDERA_TYPE_ID_H

#include <type_traits>

namespace edera{

    //=========================
    //----TYPE ID
    //=========================
    //every type gets the address of its own static variable: works with -fno-rtti
    typedef const void* type_id_t;

    template <typename T>
    struct type_id_holder
    {
        static constexpr char id = 0;
    };//[]

    template <typename T>
    constexpr type_id_t type_id(){
        return &type_id_holder<std::remove_cv_t<T>>::id;
    }//()

}//{}

#endif //EDERA_TYPE_ID_H
