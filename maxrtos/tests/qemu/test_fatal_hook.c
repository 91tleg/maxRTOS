/**
 * @file test_fatal_hook.c
 * @brief A fault no process can be blamed for ends in the
 *        application's maxrtos_fatal().
 *
 * The poll function causes it with a BKPT in the SysTick handler.
 */

#include "harness.h"
#include "maxrtos/fatal.h"
#include "maxrtos/arch/cortex_m7/fault_handlers.h"

enum
{
    C_FATAL_CALLS,
    C_BKPT_REACHED
};

static void control_main( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void application_main( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        ( void ) maxrtos_timed_wait( 0 );
    }
}

/* Replaces the kernel's weak definition. */
void maxrtos_fatal( void )
{
    EMU_RES[ C_FATAL_CALLS ]++;

    if( EMU_RES[ C_BKPT_REACHED ] != 1U )
    {
        emu_fail_reason = "fatal hook ran without the BKPT";
        emu_finish( EMU_FAIL );
    }

    if( g_maxrtos_arch_last_fault.cfsr != 0U )
    {
        emu_fail_reason =
            "the fault names a MemManage/BusFault/UsageFault cause";
        emu_finish( EMU_FAIL );
    }

    emu_finish( EMU_PASS );

    for( ;; )
    {
    }
}

void emu_test_setup( void )
{
    EMU_CREATE( control_main, PARTITION_ID_control, control_main );
    EMU_CREATE( application_main, PARTITION_ID_application, application_main );
}

int emu_test_poll( uint32_t tick )
{
    if( tick == 10U )
    {
        EMU_RES[ C_BKPT_REACHED ]++;
        __asm volatile( "bkpt #0" );
    }

    /* The hook ends the test. The tick limit means it never ran. */
    return EMU_RUNNING;
}
