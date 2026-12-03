#ifndef OBSINOS_C_SUBSET_H
#define OBSINOS_C_SUBSET_H

#include "types.h"

/* Evaluate the compiler app's bounded, safe C subset. Supports int main,
 * local int declarations/assignments, arithmetic, puts and integer printf;
 * it is not a full ISO C compiler and does not execute native code. */
bool CSubsetCompile(const char* source, int32_t* result,
                    char* output_text, size_t output_text_size);

#endif
