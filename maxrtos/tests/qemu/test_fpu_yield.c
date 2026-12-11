/**
 * @file test_fpu_yield.c
 * @brief A process that has not used the FPU cannot read what another left
 *        in it, whether it is switched to by a yield or by a blocking call.
 *
 * In each partition the main process fills the FPU registers and FPSCR and
 * then gives way: the control one by yielding, the application one by a timed
 * wait. The aux process's first FPU instruction must find them all zero. It
 * then faults, so its next life has not used the FPU again. The main
 * processes check that their own values survive.
 */

#include "fpu_test.h"

#define ROUNDS ( 10U )

enum
{
    R_CHECKS_A,
    R_CHECKS_B,
    R_LEAKS,
    R_ERR,
    R_FIRST_WHO,
    R_FIRST_REG,
    R_FIRST_GOT,
    R_FIRST_WANT
};

static void holder(
    uint32_t who,
    uint32_t block )
{
    uint32_t want[ 32 ];
    uint32_t const fpscr = 1UL << FPSCR_RMODE_SHIFT;
    uint32_t n;

    for( n = 0U;; n++ )
    {
        fp_make_pattern( want, who, n );
        fp_load( want );
        fpscr_write( fpscr );

        if( block != 0U )
        {
            ( void ) maxrtos_timed_wait( EMU_TICKS( 1U ) );
        }
        else
        {
            maxrtos_yield();
        }

        fp_check_registers( R_FIRST_WHO, R_ERR, who, want, fpscr );
    }
}

static void reader(
    uint32_t who,
    uint32_t checks )
{
    fp_check_zero( R_FIRST_WHO, R_LEAKS, who );
    EMU_RES[ checks ]++;

    /* Restart, to forget the FPU state. */
    *EMU_KERNEL_ADDRESS = 1U;
}

static void control_main( void * arg )
{
    ( void ) arg;
    holder( 1U, 0U );
}

static void control_aux( void * arg )
{
    ( void ) arg;
    reader( 2U, R_CHECKS_A );
}

static void application_main( void * arg )
{
    ( void ) arg;
    holder( 3U, 1U );
}

static void application_aux( void * arg )
{
    ( void ) arg;
    reader( 4U, R_CHECKS_B );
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

    if( EMU_RES[ R_LEAKS ] != 0U )
    {
        return EMU_FAILED( "FPU values reached another process" );
    }

    if( EMU_RES[ R_ERR ] != 0U )
    {
        return EMU_FAILED( "a process lost its own FPU values" );
    }

    if( ( EMU_RES[ R_CHECKS_A ] >= ROUNDS ) &&
        ( EMU_RES[ R_CHECKS_B ] >= ROUNDS ) )
    {
        return EMU_PASS;
    }

    return EMU_RUNNING;
}
