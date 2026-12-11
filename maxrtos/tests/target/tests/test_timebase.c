/**
 * @file test_timebase.c
 * @brief The tick period is exactly what was programmed.
 *
 * runner.py also compares the tick count with the host clock.
 */

#include "target.h"

#define RUN_TICKS ( 5000UL )

/* The first tick runs long, so measure from the second. */
#define FIRST_TICK ( 2UL )

#define NOMINAL_CYCLES ( TARGET_CPU_HZ / TARGET_TICK_HZ )

#define DEMCR      ( *( volatile uint32_t * ) 0xE000EDFCUL )
#define DWT_CTRL   ( *( volatile uint32_t * ) 0xE0001000UL )
#define DWT_CYCCNT ( *( volatile uint32_t * ) 0xE0001004UL )
#define DWT_LAR    ( *( volatile uint32_t * ) 0xE0001FB0UL )

static uint32_t s_first;
static uint32_t s_previous;

static void beat_control( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        EMU_RES[ 0 ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}
static void beat_application( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        EMU_RES[ 1 ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}

void emu_test_setup( void )
{
    EMU_CREATE( control_main, PARTITION_ID_control, beat_control );
    EMU_CREATE( control_aux, PARTITION_ID_control, beat_control );
    EMU_CREATE( application_main, PARTITION_ID_application, beat_application );
    EMU_CREATE( application_aux, PARTITION_ID_application, beat_application );

    DEMCR |= 1UL << 24U; /* TRCENA */
    DWT_LAR = 0xC5ACCE55UL;
    DWT_CYCCNT = 0U;
    DWT_CTRL |= 1UL; /* CYCCNTENA */
}

int emu_test_poll( uint32_t tick )
{
    uint32_t const now = DWT_CYCCNT;
    int result = EMU_RUNNING;

    if( tick == FIRST_TICK )
    {
        s_first = now;
    }
    else if( tick > FIRST_TICK )
    {
        uint32_t const delta = now - s_previous;

        /* A context switch can delay a tick, but not by a tenth of one. */
        if( ( delta > ( NOMINAL_CYCLES + ( NOMINAL_CYCLES / 10U ) ) ) ||
            ( delta < ( NOMINAL_CYCLES - ( NOMINAL_CYCLES / 10U ) ) ) )
        {
            result = target_fail_values(
                "cycles in one tick", delta, NOMINAL_CYCLES );
        }
    }
    else
    {
        /* not measured */
    }

    s_previous = now;

    if( ( result == EMU_RUNNING ) && ( tick >= RUN_TICKS ) )
    {
        uint32_t const elapsed = now - s_first;
        uint32_t const expected =
            ( uint32_t ) ( ( RUN_TICKS - FIRST_TICK ) * NOMINAL_CYCLES );
        uint32_t const slack = NOMINAL_CYCLES / 4U;

        if( ( elapsed > ( expected + slack ) ) ||
            ( elapsed < ( expected - slack ) ) )
        {
            result = target_fail_values( "cycles over run", elapsed, expected );
        }
        else
        {
            result = EMU_PASS;
        }
    }

    return result;
}
