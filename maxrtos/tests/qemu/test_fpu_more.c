/**
 * @file test_fpu_more.c
 * @brief More ways the FPU state is switched: in a privileged system
 *        partition, across timed waits, and a process that gives up the FPU.
 *
 * The control partition is a system partition (privileged); the application
 * partition is not.
 *
 * - control_main (privileged) holds a pattern across timed waits that tick
 *   wakes.
 * - control_aux (privileged) starts by using the FPU, giving up the state by
 *   clearing CONTROL.FPCA, which only privileged code can, and spinning past
 *   the end of its slot: it is switched like a process that never used the
 *   FPU. It then becomes a worker that yields.
 * - application_main holds a pattern across long loops the slot end
 *   interrupts and yields.
 * - application_aux waits a while, then makes its first FPU instruction: the
 *   registers must hold zero, whatever the others left in them.
 *
 * No process may be restarted.
 */

#include "fpu_test.h"
#include "maxrtos/arch/cortex_m7/fault_handlers.h"

#define CONTROL_FPCA ( 1UL << 2U )

enum
{
    R_A_ENTRIES,
    R_A_ITER,
    R_A_ERR,
    R_B_ENTRIES,
    R_B_ITER,
    R_B_ERR,
    R_C_ENTRIES,
    R_C_ITER,
    R_C_ERR,
    R_D_ENTRIES,
    R_D_ITER,
    R_D_ERR,
    R_D_LEAKS,
    R_STATUS_ERR,
    R_POLL_TICK,
    R_SPUN,
    R_FIRST_ERR_WHO,
    R_FIRST_ERR_REG,
    R_FIRST_ERR_GOT,
    R_FIRST_ERR_WANT
};

/* wait_kind: 0 yield, 1 timed wait, 2 spin and yield. */
static void worker(
    uint32_t who,
    uint32_t entries,
    uint32_t iter,
    uint32_t err,
    uint32_t wait_kind )
{
    uint32_t want[ 32 ];
    uint32_t const fpscr = ( who & 3U ) << FPSCR_RMODE_SHIFT;
    uint32_t n;

    EMU_RES[ entries ]++;

    for( n = 0U;; n++ )
    {
        maxrtos_status_t status = MAXRTOS_OK;

        fp_make_pattern( want, who, n );
        fp_load( want );
        fpscr_write( fpscr );

        switch( wait_kind )
        {
            case 0U:
                maxrtos_yield();
                break;
            case 1U:
                status = maxrtos_timed_wait( EMU_TICKS( 1U + ( n % 3U ) ) );
                break;
            default:
                fp_spin_ticks( 1U + ( n % 2U ) );
                maxrtos_yield();
                break;
        }

        if( status != MAXRTOS_OK )
        {
            fp_note_error(
                R_FIRST_ERR_WHO,
                R_STATUS_ERR,
                who,
                200U + ( uint32_t ) status,
                0U,
                0U );
        }

        fp_check_registers( R_FIRST_ERR_WHO, err, who, want, fpscr );
        EMU_RES[ iter ]++;
    }
}

static void control_main( void * arg )
{
    ( void ) arg;
    worker( 1U, R_A_ENTRIES, R_A_ITER, R_A_ERR, 1U );
}

static void control_aux( void * arg )
{
    uint32_t control;
    uint32_t start;

    ( void ) arg;

    /* Use the FPU, then give up the state. */
    __asm volatile( "vmov s0, %0" : : "r"( 0U ) : "s0" );
    __asm volatile( "mrs %0, control" : "=r"( control ) );
    __asm volatile( "msr control, %0\n\t"
                    "isb"
                    :
                    : "r"( control & ~CONTROL_FPCA )
                    : "memory" );

    start = EMU_RES[ R_POLL_TICK ];

    while( ( EMU_RES[ R_POLL_TICK ] - start ) < 8U )
    {
    }

    EMU_RES[ R_SPUN ] = 1U;
    worker( 2U, R_B_ENTRIES, R_B_ITER, R_B_ERR, 0U );
}

static void application_main( void * arg )
{
    ( void ) arg;
    worker( 3U, R_C_ENTRIES, R_C_ITER, R_C_ERR, 2U );
}

static void application_aux( void * arg )
{
    ( void ) arg;

    ( void ) maxrtos_timed_wait( EMU_TICKS( 9U ) );

    /* The first FPU instruction of this process, long after the others began
     * to fill the registers. */
    fp_check_zero( R_FIRST_ERR_WHO, R_D_LEAKS, 4U );

    worker( 4U, R_D_ENTRIES, R_D_ITER, R_D_ERR, 1U );
}

void emu_test_setup( void )
{
    EMU_CREATE( control_main, PARTITION_ID_control, control_main );
    EMU_CREATE( control_aux, PARTITION_ID_control, control_aux );
    EMU_CREATE( application_main, PARTITION_ID_application, application_main );
    EMU_CREATE( application_aux, PARTITION_ID_application, application_aux );
}

#define CHECK( cond_, why_ )                                                   \
    do                                                                         \
    {                                                                          \
        if( !( cond_ ) )                                                       \
        {                                                                      \
            return EMU_FAILED( why_ );                                         \
        }                                                                      \
    } while( 0 )

int emu_test_poll( uint32_t tick )
{
    EMU_RES[ R_POLL_TICK ] = tick;

    CHECK(
        ( EMU_RES[ R_A_ERR ] + EMU_RES[ R_B_ERR ] + EMU_RES[ R_C_ERR ] +
          EMU_RES[ R_D_ERR ] + EMU_RES[ R_D_LEAKS ] +
          EMU_RES[ R_STATUS_ERR ] ) == 0U,
        "FPU state corrupted or leaked, or a bad status (see R_FIRST_ERR_*)" );

    CHECK(
        ( EMU_RES[ R_A_ENTRIES ] <= 1U ) && ( EMU_RES[ R_B_ENTRIES ] <= 1U ) &&
            ( EMU_RES[ R_C_ENTRIES ] <= 1U ) &&
            ( EMU_RES[ R_D_ENTRIES ] <= 1U ),
        "a process that did nothing wrong was restarted" );
    CHECK(
        g_maxrtos_arch_last_fault.count == 0U,
        "an exception the fault handlers saw" );

    if( ( EMU_RES[ R_A_ITER ] > 30U ) && ( EMU_RES[ R_B_ITER ] > 30U ) &&
        ( EMU_RES[ R_C_ITER ] > 30U ) && ( EMU_RES[ R_D_ITER ] > 15U ) )
    {
        CHECK(
            EMU_RES[ R_SPUN ] == 1U,
            "the process that cleared FPCA did not resume" );

        return EMU_PASS;
    }

    return EMU_RUNNING;
}
