/**
 * @file test_process_trap.c
 * @brief A process that returns, or hits a BKPT, is restarted on its own.
 */

#include "harness.h"

enum
{
    C_RETURNS,
    C_BKPTS,
    C_CONTROL_MAIN,
    C_APPLICATION_MAIN
};

static void returns( void * arg )
{
    ( void ) arg;

    EMU_RES[ C_RETURNS ]++;
}

static void breaks( void * arg )
{
    ( void ) arg;

    EMU_RES[ C_BKPTS ]++;
    __asm volatile( "bkpt #0" );

    for( ;; )
    {
    }
}

static void control_main( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        EMU_RES[ C_CONTROL_MAIN ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void application_main( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        EMU_RES[ C_APPLICATION_MAIN ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}

void emu_test_setup( void )
{
    EMU_CREATE( control_main, PARTITION_ID_control, control_main );
    EMU_CREATE( control_aux, PARTITION_ID_control, returns );
    EMU_CREATE( application_main, PARTITION_ID_application, application_main );
    EMU_CREATE( application_aux, PARTITION_ID_application, breaks );
}

int emu_test_poll( uint32_t tick )
{
    if( tick < 100U )
    {
        return EMU_RUNNING;
    }

    if( ( EMU_RES[ C_RETURNS ] < 2U ) || ( EMU_RES[ C_BKPTS ] < 2U ) )
    {
        return EMU_FAILED( "a process was not restarted" );
    }

    if( ( EMU_RES[ C_CONTROL_MAIN ] < 2U ) ||
        ( EMU_RES[ C_APPLICATION_MAIN ] < 2U ) )
    {
        return EMU_FAILED( "a healthy process stopped running" );
    }

    return EMU_PASS;
}
