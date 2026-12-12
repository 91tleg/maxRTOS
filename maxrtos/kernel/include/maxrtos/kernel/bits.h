/**
 * @file bits.h
 * @brief Bit helpers for masks.
 */

#ifndef MAXRTOS_KERNEL_BITS_H
#define MAXRTOS_KERNEL_BITS_H

#include <stdint.h>

/* Index of the lowest set bit of a non-zero mask, by de Bruijn
 * multiplication: the product's top five bits identify the isolated bit. */
static inline uint32_t maxrtos_kernel_lowest_set_bit( uint32_t mask )
{
    static const uint8_t s_bit_index[ 32 ] = {
        0U,  1U,  28U, 2U,  29U, 14U, 24U, 3U,  30U, 22U, 20U,
        15U, 25U, 17U, 4U,  8U,  31U, 27U, 13U, 23U, 21U, 19U,
        16U, 7U,  26U, 12U, 18U, 6U,  11U, 5U,  10U, 9U };

    uint32_t isolated;

    isolated = mask & ( ~mask + 1U );

    return s_bit_index[ ( isolated * UINT32_C( 0x077CB531 ) ) >> 27U ];
}

#endif /* MAXRTOS_KERNEL_BITS_H */
