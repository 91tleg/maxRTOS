/**
 * @file assert.h
 * @brief Checks of the kernel's own invariants.
 */

#ifndef MAXRTOS_KERNEL_ASSERT_H
#define MAXRTOS_KERNEL_ASSERT_H

#include "maxrtos/fatal.h"

/**
 * @brief Stop if condition is false.
 *
 * For what can only be false through a bug in the kernel. A bad argument or
 * configuration gets an error status instead. Stays on in every build.
 */
#define MAXRTOS_ASSERT( condition )                                            \
    do                                                                         \
    {                                                                          \
        if( !( condition ) )                                                   \
        {                                                                      \
            maxrtos_fatal();                                                   \
        }                                                                      \
    } while( 0 )

#endif /* MAXRTOS_KERNEL_ASSERT_H */
