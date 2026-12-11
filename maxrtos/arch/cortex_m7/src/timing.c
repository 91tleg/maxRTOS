/**
 * @file timing.c
 * @brief Cortex-M7 implementation of the public timing interface.
 */

#include <stdint.h>

#include "maxrtos/timing.h"
#include "maxrtos/arch/cortex_m7/svc.h"

maxrtos_status_t maxrtos_periodic_wait( void )
{
    register uint32_t r0 __asm( "r0" ) = 0U;

    __asm volatile( "svc %1"
                    : "+r"( r0 )
                    : "i"( MAXRTOS_SVC_PERIODIC_WAIT )
                    : "memory" );

    return ( maxrtos_status_t ) r0;
}

maxrtos_status_t maxrtos_timed_wait( maxrtos_time_t delay )
{
    maxrtos_status_t status = MAXRTOS_OK;

    if( delay == 0 )
    {
        /* A yield, which SVC_Handler switches on directly. */
        __asm volatile( "svc %0" : : "i"( MAXRTOS_SVC_YIELD ) : "memory" );
    }
    else
    {
        register uint32_t r0 __asm( "r0" ) = ( uint32_t ) delay;
        register uint32_t r1 __asm( "r1" ) =
            ( uint32_t ) ( ( uint64_t ) delay >> 32U );

        __asm volatile( "svc %2"
                        : "+r"( r0 )
                        : "r"( r1 ), "i"( MAXRTOS_SVC_TIMED_WAIT )
                        : "memory" );

        status = ( maxrtos_status_t ) r0;
    }

    return status;
}

maxrtos_time_t maxrtos_get_time( void )
{
    register uint32_t r0 __asm( "r0" ) = 0U;
    register uint32_t r1 __asm( "r1" ) = 0U;

    __asm volatile( "svc %2"
                    : "+r"( r0 ), "+r"( r1 )
                    : "i"( MAXRTOS_SVC_TIME_GET )
                    : "memory" );

    uint64_t const now = ( ( uint64_t ) r1 << 32U ) | r0;

    return ( maxrtos_time_t ) now;
}
