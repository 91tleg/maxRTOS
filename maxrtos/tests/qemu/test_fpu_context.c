/**
 * @file test_fpu_context.c
 * @brief FPU state survives every kind of switch and never reaches
 *        another process.
 *
 * - control_main, application_main: hold patterns across yields and preemption.
 * - control_aux: holds a pattern while blocked in a receive.
 * - application_aux: must read zeros on first use, then faults with the state
 *   live.
 */

#include "fpu_test.h"
#include "maxrtos/queue_port.h"
#include "maxrtos/arch/cortex_m7/fault_handlers.h"

#define QA ( PORT_ID_qa )

#define MIN_WORKER_ITERATIONS ( 40U )
#define MIN_RECEIVES          ( 30U )
#define MIN_DOUBLE_RUNS       ( 8U )
#define OBSERVER_LIVES        ( 20U )

#define DOUBLE_TERMS ( 2048U )
/* sum of i * 0.5 for i < 2048 */
#define DOUBLE_EXPECTED ( 1048064.0 )

enum
{
    R_A_ITER,
    R_A_ERR,
    R_A_SENT,
    R_B_ITER,
    R_B_ERR,
    R_B_STATUS_ERR,
    R_C_ITER,
    R_C_ERR,
    R_C_DOUBLE_RUNS,
    R_C_DOUBLE_ERR,
    R_D_LIVES,
    R_D_LEAKS,
    R_D_ERR,
    R_D_FAULTS,
    R_FIRST_ERR_WHO,
    R_FIRST_ERR_REG,
    R_FIRST_ERR_GOT,
    R_FIRST_ERR_WANT
};

/* Switches contexts in the middle of compiler-allocated FPU work. */
static uint32_t double_workload( void )
{
    double acc = 0.0;
    uint32_t i;

    for( i = 0U; i < DOUBLE_TERMS; i++ )
    {
        acc += ( double ) i * 0.5;

        if( ( i % 128U ) == 0U )
        {
            ( void ) maxrtos_timed_wait( 0 );
        }
    }

    return ( acc == DOUBLE_EXPECTED ) ? 1U : 0U;
}

/* Rounds toward plus infinity. Also sends to control_aux. */
static void control_main( void * arg )
{
    uint32_t want[ 32 ];
    uint32_t const fpscr = 1UL << FPSCR_RMODE_SHIFT;
    uint32_t n;

    ( void ) arg;

    for( n = 0U;; n++ )
    {
        fp_make_pattern( want, 1U, n );
        fp_load( want );
        fpscr_write( fpscr );

        switch( n % 3U )
        {
            case 0U:
                fp_spin_ticks( 2U );
                break;
            case 1U:
                ( void ) maxrtos_timed_wait( 0 );
                break;
            default:
                ( void ) maxrtos_timed_wait( 0 );
                ( void ) maxrtos_timed_wait( 0 );
                break;
        }

        fp_check_registers( R_FIRST_ERR_WHO, R_A_ERR, 1U, want, fpscr );

        if( ( EMU_RES[ R_A_SENT ] - EMU_RES[ R_B_ITER ] ) < 3U )
        {
            uint32_t token = EMU_RES[ R_A_SENT ];

            if( maxrtos_queue_port_send( QA, &token, sizeof( token ), 0U ) ==
                MAXRTOS_OK )
            {
                EMU_RES[ R_A_SENT ]++;
            }
        }

        fp_check_registers( R_FIRST_ERR_WHO, R_A_ERR, 1U, want, fpscr );
        EMU_RES[ R_A_ITER ]++;
    }
}

static void control_aux( void * arg )
{
    uint32_t want[ 32 ];
    uint32_t const fpscr = 3UL << FPSCR_RMODE_SHIFT;
    uint32_t token;
    uint32_t n;

    ( void ) arg;

    for( n = 0U;; n++ )
    {
        maxrtos_status_t status;

        fp_make_pattern( want, 2U, n );
        fp_load( want );
        fpscr_write( fpscr );

        token = 0xFFFFFFFFU;
        status = maxrtos_queue_port_receive(
            QA, &token, sizeof( token ), MAXRTOS_TIMEOUT_INFINITE );

        if( ( status != MAXRTOS_OK ) || ( token != n ) )
        {
            fp_note_error(
                R_FIRST_ERR_WHO,
                R_B_STATUS_ERR,
                2U,
                200U + ( uint32_t ) status,
                token,
                n );
        }

        fp_check_registers( R_FIRST_ERR_WHO, R_B_ERR, 2U, want, fpscr );
        EMU_RES[ R_B_ITER ]++;
    }
}

/* Rounds toward minus infinity. */
static void application_main( void * arg )
{
    uint32_t want[ 32 ];
    uint32_t const fpscr = 2UL << FPSCR_RMODE_SHIFT;
    uint32_t n;

    ( void ) arg;

    for( n = 0U;; n++ )
    {
        fp_make_pattern( want, 3U, n );
        fp_load( want );
        fpscr_write( fpscr );

        if( ( n % 4U ) == 3U )
        {
            /* The workload used the registers, so reload before checking. */
            if( double_workload() == 1U )
            {
                EMU_RES[ R_C_DOUBLE_RUNS ]++;
            }
            else
            {
                EMU_RES[ R_C_DOUBLE_ERR ]++;
            }

            fp_load( want );
            fpscr_write( fpscr );
        }

        switch( n % 3U )
        {
            case 0U:
                fp_spin_ticks( 1U );
                break;
            case 1U:
                ( void ) maxrtos_timed_wait( 0 );
                break;
            default:
                fp_spin_ticks( 3U );
                break;
        }

        fp_check_registers( R_FIRST_ERR_WHO, R_C_ERR, 3U, want, fpscr );
        EMU_RES[ R_C_ITER ]++;
    }
}

/* Dirties the registers on a deep stack, yields, then faults. */
static void __attribute__( ( noinline ) ) deep_life( uint32_t life )
{
    uint32_t seen[ 32 ];
    uint32_t seen_fpscr;
    uint32_t dirt[ 32 ];
    uint32_t i;

    /* This life has not used the FPU yet: expect zeros. */
    fp_store( seen );
    seen_fpscr = fpscr_read();

    for( i = 0U; i < 32U; i++ )
    {
        if( seen[ i ] != 0U )
        {
            fp_note_error( R_FIRST_ERR_WHO, R_D_LEAKS, 4U, i, seen[ i ], 0U );
        }
    }

    if( seen_fpscr != 0U )
    {
        fp_note_error( R_FIRST_ERR_WHO, R_D_LEAKS, 4U, 100U, seen_fpscr, 0U );
    }

    EMU_RES[ R_D_LIVES ] = life + 1U;

    fp_make_pattern( dirt, 4U, life );
    fp_load( dirt );
    fpscr_write( ( 1UL << FPSCR_RMODE_SHIFT ) | 0x1FU );
    ( void ) maxrtos_timed_wait( 0 );
    ( void ) maxrtos_timed_wait( 0 );
    fp_check_registers(
        R_FIRST_ERR_WHO,
        R_D_ERR,
        4U,
        dirt,
        ( 1UL << FPSCR_RMODE_SHIFT ) | 0x1FU );

    EMU_RES[ R_D_FAULTS ]++;
    *EMU_KERNEL_ADDRESS = 0xDEADU;
}

/* Passed in r0, to check that a restart leaves the new frame intact. */
#define OBSERVER_ARG ( ( void * ) 0xA5C3E10FUL )

/* Each life must read zeros, then faults with FPU state live.
 *
 * The shallow life faults with the stack pointer at the very top, so its frame
 * is where the new one is built: a lazy save that was not cancelled would
 * overwrite it. */
static void application_aux( void * arg )
{
    uint32_t const life = EMU_RES[ R_D_LIVES ];

    if( arg != OBSERVER_ARG )
    {
        fp_note_error(
            R_FIRST_ERR_WHO,
            R_D_ERR,
            5U,
            300U,
            ( uint32_t ) arg,
            0xA5C3E10FUL );
    }

    if( life < OBSERVER_LIVES )
    {
        if( ( life % 2U ) == 0U )
        {
            deep_life( life );
        }
        else
        {
            uint32_t acc;
            uint32_t t;

            __asm volatile( "vmov %0, s0\n\t"
                            "vmov %1, s15\n\t"
                            "orr %0, %0, %1\n\t"
                            "vmov %1, s16\n\t"
                            "orr %0, %0, %1\n\t"
                            "vmov %1, s31\n\t"
                            "orr %0, %0, %1\n\t"
                            "vmrs %1, fpscr\n\t"
                            "orr %0, %0, %1"
                            : "=&r"( acc ), "=&r"( t )
                            :
                            : "cc" );

            if( acc != 0U )
            {
                fp_note_error( R_FIRST_ERR_WHO, R_D_LEAKS, 5U, 0U, acc, 0U );
            }

            EMU_RES[ R_D_LIVES ] = life + 1U;
            EMU_RES[ R_D_FAULTS ]++;

            /* No compiled function can fault with the stack pointer at the very
             * top. */
            __asm volatile( "vmov s0, %0\n\t"
                            "vmov s15, %0\n\t"
                            "vmov s16, %0\n\t"
                            "vmov s31, %0\n\t"
                            "vmsr fpscr, %0\n\t"
                            "mov sp, %2\n\t"
                            "str %0, [%1]"
                            :
                            : "r"( 0xD1D1D1D1UL ),
                              "r"( EMU_KERNEL_ADDRESS ),
                              "r"( ( uint32_t ) maxrtos_stack_application_aux +
                                   PROCESS_STACK_SIZE_application_aux )
                            : "s0", "s15", "s16", "s31", "cc", "memory" );
        }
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

    {
        maxrtos_process_id_t id;

        if( maxrtos_process_create(
                maxrtos_stack_application_aux,
                PROCESS_STACK_SIZE_application_aux,
                PARTITION_ID_application,
                PROCESS_PRIORITY_application_aux,
                application_aux,
                OBSERVER_ARG,
                &id ) != MAXRTOS_OK )
        {
            /* The tick limit reports it. */
            emu_fail_reason = "process create failed";
            for( ;; )
            {
            }
        }
    }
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
    uint32_t const errors = EMU_RES[ R_A_ERR ] + EMU_RES[ R_B_ERR ] +
                            EMU_RES[ R_B_STATUS_ERR ] + EMU_RES[ R_C_ERR ] +
                            EMU_RES[ R_C_DOUBLE_ERR ] + EMU_RES[ R_D_ERR ] +
                            EMU_RES[ R_D_LEAKS ];

    ( void ) tick;

    CHECK( errors == 0U, "FPU state corrupted or leaked (see R_FIRST_ERR_*)" );

    /* Every fault is the observer's own. */
    CHECK(
        g_maxrtos_arch_last_fault.count == EMU_RES[ R_D_FAULTS ],
        "a fault other than the observer's (FPU disabled? stack?)" );

    if( ( EMU_RES[ R_A_ITER ] < MIN_WORKER_ITERATIONS ) ||
        ( EMU_RES[ R_B_ITER ] < MIN_RECEIVES ) ||
        ( EMU_RES[ R_C_ITER ] < MIN_WORKER_ITERATIONS ) ||
        ( EMU_RES[ R_C_DOUBLE_RUNS ] < MIN_DOUBLE_RUNS ) ||
        ( EMU_RES[ R_D_LIVES ] < OBSERVER_LIVES ) )
    {
        return EMU_RUNNING;
    }

    CHECK(
        EMU_RES[ R_D_FAULTS ] == OBSERVER_LIVES,
        "the observer did not fault once per life" );

    return EMU_PASS;
}
