//
// Created by Fabio Gagliardi on 08/09/18.
//

#ifndef EDERA_STRING_UTILS_H
#define EDERA_STRING_UTILS_H

#include "edera/memory/memory.h"

//compile-time error when a literal nullptr is passed (a runtime null still aborts with EDERA_MEM_ASSERT)
#define EDERA_ERROR_IF_EMPTY_STRING EDERA_ERROR_IF(_str == nullptr, "null string")


#endif //EDERA_STRING_UTILS_H
