/**
 * @file test_svc_number.c
 * @brief An unknown system call restarts only the caller.
 */

#include "harness.h"

enum
{
    C_ATTEMPTS,
    C_OTHER
};

static void bad_caller( void * arg )
{
    ( void ) arg;

    EMU_RES[ C_ATTEMPTS ]++;
    __asm volatile( "svc #200" );

    for( ;; )
    {
    }
}

static void idle_peer( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void other_partition( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        EMU_RES[ C_OTHER ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}

void emu_test_setup( void )
{
    EMU_CREATE( control_main, PARTITION_ID_control, idle_peer );
    EMU_CREATE( control_aux, PARTITION_ID_control, bad_caller );
    EMU_CREATE( application_main, PARTITION_ID_application, other_partition );
}

int emu_test_poll( uint32_t tick )
{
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
