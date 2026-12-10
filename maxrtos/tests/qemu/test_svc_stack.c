/**
 * @file test_svc_stack.c
 * @brief A system call from a bad stack pointer touches no kernel memory.
 */

#include "harness.h"
#include "maxrtos/arch/cortex_m7/svc.h"

enum
{
    C_ATTEMPTS,
    C_OTHER
};

#define UNTOUCHED ( 0x11111111UL )
#define PC_SLOT   ( 44U )

_Static_assert(
    MAXRTOS_SVC_TIME_GET == 14,
    "update the svc numbers below" );

/* Kernel memory. */
static volatile uint32_t s_victim[ 128 ] __attribute__( ( aligned( 8 ) ) );

/* The kernel reads the call number from the saved PC, so PC_SLOT is made to
 * point just past this "get time" call. */
__attribute__( (
    naked,
    used ) ) static void
get_time_call( void )
{
    __asm volatile( "svc #14\n bx lr" );
}

static void attacker( void * arg )
{
    ( void ) arg;

    EMU_RES[ C_ATTEMPTS ]++;
    __asm volatile( "mov sp, %0\n svc #14"
                    :
                    : "r"( &s_victim[64] )
                    : "memory" );

    for( ;; )
    {
    }
}

static void idle_peer( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        maxrtos_yield();
    }
}

static void other_partition( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        EMU_RES[ C_OTHER ]++;
        maxrtos_yield();
    }
}

void emu_test_setup( void )
{
    for( uint32_t i = 0U; i < 128U; i++ )
    {
        s_victim[ i ] = UNTOUCHED;
    }

    s_victim[ PC_SLOT ] = ( ( uint32_t ) get_time_call & ~1UL ) + 2U;

    EMU_CREATE( control_main, PARTITION_ID_control, idle_peer );
    EMU_CREATE( control_aux, PARTITION_ID_control, attacker );
    EMU_CREATE( application_main, PARTITION_ID_application, other_partition );
}

int emu_test_poll( uint32_t tick )
{
    for( uint32_t i = 0U; i < 128U; i++ )
    {
        if( ( i != PC_SLOT ) && ( s_victim[ i ] != UNTOUCHED ) )
        {
            return EMU_FAILED( "the kernel wrote into its own memory" );
        }
    }

    if( tick < 100U )
    {
        return EMU_RUNNING;
    }

    if( EMU_RES[ C_ATTEMPTS ] < 2U )
    {
        return EMU_FAILED( "the process was not restarted" );
    }

    if( EMU_RES[ C_OTHER ] == 0U )
    {
        return EMU_FAILED( "the other partition did not run" );
    }

    return EMU_PASS;
}
