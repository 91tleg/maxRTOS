/**
 * @file test_hm_restart_process.c
 * @brief A memory fault restarts only the faulting process.
 */

#include "harness.h"

enum
{
    C_AUX_ENTRIES,
    C_CONTROL_MAIN,
    C_APPLICATION_MAIN,
    C_APPLICATION_AUX
};

#define MIN_RESTARTS ( 5U )
#define MIN_PROGRESS ( 50U )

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
static void application_aux( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        EMU_RES[ C_APPLICATION_AUX ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void control_aux( void * arg )
{
    ( void ) arg;

    EMU_RES[ C_AUX_ENTRIES ]++;
    *EMU_KERNEL_ADDRESS = 0xDEADU; /* MemManage fault */

    for( ;; )
    {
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
    ( void ) tick;

    if( ( EMU_RES[ C_AUX_ENTRIES ] >= MIN_RESTARTS ) &&
        ( EMU_RES[ C_CONTROL_MAIN ] >= MIN_PROGRESS ) &&
        ( EMU_RES[ C_APPLICATION_MAIN ] >= MIN_PROGRESS ) &&
        ( EMU_RES[ C_APPLICATION_AUX ] >= MIN_PROGRESS ) )
    {
        return EMU_PASS;
    }

    return EMU_RUNNING;
}
