/**
 * @file test_stack_lazy.c
 * @brief A refused context leaves no lazy FPU save pending.
 *
 * The hardware saves s0-s15 later, at an address fixed when the exception
 * began. If not cancelled, the next FPU instruction writes there.
 * application_aux aims it at a canary outside its stack.
 */

#include "fpu_test.h"

enum
{
    R_TICK,
    R_LIFE,
    R_ENTRIES,
    R_A,
    R_B,
    R_C
};

#define CANARY_WORDS ( 17U )

/* s0 is 32 bytes into the frame, and sp is one frame above it. */
#define FRAME_WORD   ( 256U )
#define FRAME_SP     ( ( uint32_t ) &EMU_RES[ FRAME_WORD ] + 104U )
#define CANARY( i_ ) ( 0xC0FFEE00UL + ( i_ ) )

static void control_main( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        EMU_RES[ R_A ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void control_aux( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        EMU_RES[ R_B ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void application_main( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        EMU_RES[ R_C ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void application_aux( void * arg )
{
    volatile uint32_t * const canary = &EMU_RES[ FRAME_WORD + 8U ];
    uint32_t pattern[ 32 ];
    uint32_t i;

    ( void ) arg;

    EMU_RES[ R_ENTRIES ]++;

    if( EMU_RES[ R_LIFE ] < 1U )
    {
        EMU_RES[ R_LIFE ]++;

        for( i = 0U; i < CANARY_WORDS; i++ )
        {
            canary[ i ] = CANARY( i );
        }

        fp_make_pattern( pattern, 1U, 0U );
        fp_load( pattern );

        /* Never returns. */
        __asm volatile( "mov sp, %[sp]\n\t"
                        "1: b 1b"
                        :
                        : [sp] "r"( FRAME_SP ) );
    }

    for( ;; )
    {
        ( void ) maxrtos_timed_wait( 0 );
    }
}

void emu_test_setup( void )
{
    EMU_CREATE( control_main, PARTITION_ID_control, control_main );
    EMU_CREATE( control_aux, PARTITION_ID_control, control_aux );
    EMU_CREATE( application_main, PARTITION_ID_application, application_main );
    EMU_CREATE( application_aux, PARTITION_ID_application, application_aux );
}

int emu_test_poll( uint32_t tick )
{
    EMU_RES[ R_TICK ] = tick;

    if( ( EMU_RES[ R_ENTRIES ] >= 2U ) && ( EMU_RES[ R_A ] > 10U ) &&
        ( EMU_RES[ R_C ] > 10U ) )
    {
        volatile uint32_t const * const canary = &EMU_RES[ FRAME_WORD + 8U ];
        uint32_t i;

        for( i = 0U; i < CANARY_WORDS; i++ )
        {
            if( canary[ i ] != CANARY( i ) )
            {
                return EMU_FAILED(
                    "a lazy FPU save landed at the frame of a refused "
                    "context" );
            }
        }

        return EMU_PASS;
    }

    return EMU_RUNNING;
}
