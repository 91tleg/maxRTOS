/**
 * @file test_timed_wait.c
 * @brief maxrtos_timed_wait() and maxrtos_get_time().
 *
 * control_main: short and long waits are never early, nor later than the delay
 * plus a major frame.
 * control_aux: runs while control_main waits.
 * application_main: a delay of 0 returns at once; an infinite one is rejected.
 * application_aux: the time never goes back.
 */

#include "harness.h"
#include "maxrtos/timing.h"

enum
{
    C_WAITS,
    C_BAD_RESULT,
    C_TOO_SHORT,
    C_TOO_LONG,
    C_PEER,
    C_ZERO_WAITS,
    C_ZERO_BAD,
    C_INFINITE_REJECTED,
    C_TIME_BACKWARDS,
    C_TIME_ADVANCES
};

#define SHORT_WAIT     EMU_TICKS( 2U )
#define LONG_WAIT      EMU_TICKS( 20U )
#define MAJOR_FRAME    EMU_TICKS( 8U )
#define MIN_WAITS      ( 6U )
#define MIN_PEER       ( 100U )
#define MIN_ZERO_WAITS ( 20U )

static void control_main( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        maxrtos_time_t before;
        maxrtos_time_t elapsed;
        maxrtos_time_t delay;

        delay = ( ( EMU_RES[ C_WAITS ] % 2U ) == 0U ) ? SHORT_WAIT : LONG_WAIT;
        before = maxrtos_get_time();

        if( maxrtos_timed_wait( delay ) != MAXRTOS_OK )
        {
            EMU_RES[ C_BAD_RESULT ]++;
        }

        elapsed = maxrtos_get_time() - before;

        /* The tick the call fell in does not count. */
        if( elapsed < ( delay + EMU_TICKS( 1U ) ) )
        {
            EMU_RES[ C_TOO_SHORT ]++;
        }

        if( elapsed > ( delay + MAJOR_FRAME ) )
        {
            EMU_RES[ C_TOO_LONG ]++;
        }

        EMU_RES[ C_WAITS ]++;
    }
}

static void control_aux( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        EMU_RES[ C_PEER ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void application_main( void * arg )
{
    ( void ) arg;

    if( maxrtos_timed_wait( MAXRTOS_TIMEOUT_INFINITE ) ==
        MAXRTOS_ERR_INVALID_ARG )
    {
        EMU_RES[ C_INFINITE_REJECTED ] = 1U;
    }

    for( ;; )
    {
        if( maxrtos_timed_wait( 0U ) != MAXRTOS_OK )
        {
            EMU_RES[ C_ZERO_BAD ]++;
        }

        EMU_RES[ C_ZERO_WAITS ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void application_aux( void * arg )
{
    maxrtos_time_t previous;

    ( void ) arg;
    previous = maxrtos_get_time();

    for( ;; )
    {
        maxrtos_time_t now;

        now = maxrtos_get_time();

        if( now < previous )
        {
            EMU_RES[ C_TIME_BACKWARDS ]++;
        }
        else if( now > previous )
        {
            EMU_RES[ C_TIME_ADVANCES ]++;
        }

        previous = now;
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
    ( void ) tick;

    if( EMU_RES[ C_BAD_RESULT ] != 0U )
    {
        return EMU_FAILED( "maxrtos_timed_wait() did not return MAXRTOS_OK" );
    }

    if( EMU_RES[ C_TOO_SHORT ] != 0U )
    {
        return EMU_FAILED( "a timed wait returned before its delay" );
    }

    if( EMU_RES[ C_TOO_LONG ] != 0U )
    {
        return EMU_FAILED(
            "a timed wait lasted longer than its delay and a major frame" );
    }

    if( EMU_RES[ C_ZERO_BAD ] != 0U )
    {
        return EMU_FAILED(
            "maxrtos_timed_wait( 0 ) did not return MAXRTOS_OK" );
    }

    if( EMU_RES[ C_TIME_BACKWARDS ] != 0U )
    {
        return EMU_FAILED( "maxrtos_get_time() went backwards" );
    }

    if( ( EMU_RES[ C_WAITS ] >= MIN_WAITS ) &&
        ( EMU_RES[ C_PEER ] >= MIN_PEER ) &&
        ( EMU_RES[ C_ZERO_WAITS ] >= MIN_ZERO_WAITS ) &&
        ( EMU_RES[ C_INFINITE_REJECTED ] == 1U ) &&
        ( EMU_RES[ C_TIME_ADVANCES ] >= 1U ) )
    {
        return EMU_PASS;
    }

    return EMU_RUNNING;
}
