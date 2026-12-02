//
// edera - trivially relocatable trait: can an object be moved with a byte copy (memcpy)?
//

#ifndef EDERA_RELOCATABLE_H
#define EDERA_RELOCATABLE_H

#include <type_traits>

namespace edera{

    //=====================================================================================
    //  is_trivially_relocatable<T>: true if an object of T can be moved to another address
    //  with a byte copy, the old bytes then dropped without running the destructor.
    //  Needed by containers in a blocks_allocator: its expand() moves the buffer with memcpy.
    //
    //  - default: std::is_trivially_copyable<T> (always safe)
    //  - C++17 cannot detect more. A type with a destructor or move constructor that holds
    //    no pointer to itself (e.g. it owns a heap buffer) can opt in:
    //        template<> struct edera::is_trivially_relocatable<my_type> : std::true_type {};
    //  - never opt in standard library types (e.g. std::string): it depends on the
    //    implementation (libstdc++ std::string points to its own inline buffer)
    //=====================================================================================
    template <typename T>
    struct is_trivially_relocatable : std::is_trivially_copyable<T> {};

}//{}

#endif //EDERA_RELOCATABLE_H
