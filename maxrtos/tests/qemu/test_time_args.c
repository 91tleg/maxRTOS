/**
 * @file test_time_args.c
 * @brief 64-bit times cross the system call boundary whole, and negative
 *        timeouts are rejected.
 *
 * Every blocking call waits with a timeout whose low word alone is one tick,
 * and is released a few ticks later: losing the high word would time it out.
 * The kernel time is moved past 32 bits first, so maxrtos_get_time() has to
 * return both words.
 */

#include "harness.h"
#include "maxrtos/buffer.h"
#include "maxrtos/mutex.h"
#include "maxrtos/semaphore.h"
#include "maxrtos/timing.h"
#include "maxrtos/kernel/buffer.h"
#include "maxrtos/kernel/mutex.h"
#include "maxrtos/kernel/semaphore.h"
#include "maxrtos/kernel/tick.h"

enum
{
    R_OWNS_MUTEX,
    R_STEP,
    R_PASSED,
    R_FAILED_STEP,
    R_REJECTED,
    R_DELAY_STARTED,
    R_DELAY_ENDED
};

enum
{
    STEP_SEMAPHORE = 1,
    STEP_MUTEX,
    STEP_BUFFER_RECEIVE,
    STEP_BUFFER_SEND,
    STEP_QUEUE_RECEIVE,
    STEP_QUEUE_SEND
};

#define WAITS      ( 6U )
#define REJECTIONS ( 7U )

#define LATE_TIME    ( INT64_C( 3 ) << 32 )
#define LONG_TIMEOUT ( ( INT64_C( 1 ) << 32 ) + EMU_TICKS( 1U ) )
#define HOLD         EMU_TICKS( 5U )
#define NEGATIVE     ( MAXRTOS_TIMEOUT_INFINITE - 1 )

/* Fixed: processes cannot read the harness's own variables. */
#define SEM_ID    ( 0U )
#define MUTEX_ID  ( 0U )
#define BUFFER_ID ( 0U )

static void count_rejection( maxrtos_status_t status )
{
    if( status == MAXRTOS_ERR_INVALID_ARG )
    {
        EMU_RES[ R_REJECTED ]++;
    }
}

/* A wait passes if it was released, not timed out. */
static void judge(
    uint32_t step,
    maxrtos_status_t status,
    maxrtos_time_t start )
{
    if( ( status == MAXRTOS_OK ) && ( ( maxrtos_get_time() - start ) >= HOLD ) )
    {
        EMU_RES[ R_PASSED ]++;
    }
    else
    {
        EMU_RES[ R_FAILED_STEP ] = step;
    }
}

static maxrtos_time_t begin( uint32_t step )
{
    maxrtos_time_t const start = maxrtos_get_time();

    EMU_RES[ R_STEP ] = step;

    return start;
}

static void control_main( void * arg )
{
    uint32_t value = 0U;
    maxrtos_time_t start;
    uint32_t i;

    ( void ) arg;

    while( ( maxrtos_get_time() < LATE_TIME ) ||
           ( EMU_RES[ R_OWNS_MUTEX ] == 0U ) )
    {
        maxrtos_yield();
    }

    count_rejection( maxrtos_timed_wait( NEGATIVE ) );
    count_rejection( maxrtos_semaphore_wait( SEM_ID, NEGATIVE ) );
    count_rejection( maxrtos_mutex_lock( MUTEX_ID, NEGATIVE ) );
    count_rejection(
        maxrtos_buffer_send( BUFFER_ID, &value, sizeof( value ), NEGATIVE ) );
    count_rejection( maxrtos_buffer_receive(
        BUFFER_ID, &value, sizeof( value ), NEGATIVE ) );
    count_rejection( maxrtos_queue_port_send(
        PORT_ID_qa, &value, sizeof( value ), NEGATIVE ) );
    count_rejection( maxrtos_queue_port_receive(
        PORT_ID_qa, &value, sizeof( value ), NEGATIVE ) );

    start = begin( STEP_SEMAPHORE );
    judge(
        STEP_SEMAPHORE, maxrtos_semaphore_wait( SEM_ID, LONG_TIMEOUT ), start );

    start = begin( STEP_MUTEX );
    judge( STEP_MUTEX, maxrtos_mutex_lock( MUTEX_ID, LONG_TIMEOUT ), start );

    start = begin( STEP_BUFFER_RECEIVE );
    judge(
        STEP_BUFFER_RECEIVE,
        maxrtos_buffer_receive(
            BUFFER_ID, &value, sizeof( value ), LONG_TIMEOUT ),
        start );

    /* The buffer holds one message: fill it, then wait for room. */
    ( void ) maxrtos_buffer_send( BUFFER_ID, &value, sizeof( value ), 0 );
    start = begin( STEP_BUFFER_SEND );
    judge(
        STEP_BUFFER_SEND,
        maxrtos_buffer_send( BUFFER_ID, &value, sizeof( value ), LONG_TIMEOUT ),
        start );

    start = begin( STEP_QUEUE_RECEIVE );
    judge(
        STEP_QUEUE_RECEIVE,
        maxrtos_queue_port_receive(
            PORT_ID_qa, &value, sizeof( value ), LONG_TIMEOUT ),
        start );

    for( i = 0U; i < PORT_CAPACITY_qa; i++ )
    {
        ( void ) maxrtos_queue_port_send(
            PORT_ID_qa, &value, sizeof( value ), 0 );
    }

    start = begin( STEP_QUEUE_SEND );
    judge(
        STEP_QUEUE_SEND,
        maxrtos_queue_port_send(
            PORT_ID_qa, &value, sizeof( value ), LONG_TIMEOUT ),
        start );

    for( ;; )
    {
        maxrtos_yield();
    }
}

/* Stay READY, so the other process can block, then release it. */
static void hold_during( uint32_t step )
{
    maxrtos_time_t start;

    while( EMU_RES[ R_STEP ] != step )
    {
        maxrtos_yield();
    }

    start = maxrtos_get_time();

    while( ( maxrtos_get_time() - start ) < ( HOLD + EMU_TICKS( 1U ) ) )
    {
        maxrtos_yield();
    }
}

static void control_aux( void * arg )
{
    uint32_t value = 0U;

    ( void ) arg;

    ( void ) maxrtos_mutex_lock( MUTEX_ID, 0 );
    EMU_RES[ R_OWNS_MUTEX ] = 1U;

    hold_during( STEP_SEMAPHORE );
    ( void ) maxrtos_semaphore_signal( SEM_ID );

    hold_during( STEP_MUTEX );
    ( void ) maxrtos_mutex_unlock( MUTEX_ID );

    hold_during( STEP_BUFFER_RECEIVE );
    ( void ) maxrtos_buffer_send( BUFFER_ID, &value, sizeof( value ), 0 );

    hold_during( STEP_BUFFER_SEND );
    ( void ) maxrtos_buffer_receive( BUFFER_ID, &value, sizeof( value ), 0 );

    hold_during( STEP_QUEUE_RECEIVE );
    ( void ) maxrtos_queue_port_send( PORT_ID_qa, &value, sizeof( value ), 0 );

    hold_during( STEP_QUEUE_SEND );
    ( void ) maxrtos_queue_port_receive(
        PORT_ID_qa, &value, sizeof( value ), 0 );

    for( ;; )
    {
        maxrtos_yield();
    }
}

static void application_main( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        maxrtos_yield();
    }
}

/* This delay outlasts the test. */
static void application_aux( void * arg )
{
    ( void ) arg;

    while( maxrtos_get_time() < LATE_TIME )
    {
        maxrtos_yield();
    }

    EMU_RES[ R_DELAY_STARTED ] = 1U;
    ( void ) maxrtos_timed_wait( LONG_TIMEOUT );
    EMU_RES[ R_DELAY_ENDED ] = 1U;

    for( ;; )
    {
        maxrtos_yield();
    }
}

void emu_test_setup( void )
{
    maxrtos_semaphore_id_t semaphore;
    maxrtos_mutex_id_t mutex;
    maxrtos_buffer_id_t buffer;
    uint32_t i;

    if( ( maxrtos_semaphore_create(
              PARTITION_ID_control, 0U, 1U, &semaphore ) != MAXRTOS_OK ) ||
        ( maxrtos_mutex_create( PARTITION_ID_control, &mutex ) !=
          MAXRTOS_OK ) ||
        ( maxrtos_buffer_create(
              PARTITION_ID_control,
              sizeof( uint32_t ),
              1U,
              MAXRTOS_QUEUING_FIFO,
              &buffer ) != MAXRTOS_OK ) ||
        ( semaphore != SEM_ID ) || ( mutex != MUTEX_ID ) ||
        ( buffer != BUFFER_ID ) )
    {
        emu_fail_reason = "object create failed";
        for( ;; )
        {
        }
    }

    for( i = 0U; i <= R_DELAY_ENDED; i++ )
    {
        EMU_RES[ i ] = 0U;
    }

    EMU_CREATE( control_main, PARTITION_ID_control, control_main );
    EMU_CREATE( control_aux, PARTITION_ID_control, control_aux );
    EMU_CREATE( application_main, PARTITION_ID_application, application_main );
    EMU_CREATE( application_aux, PARTITION_ID_application, application_aux );
}

int emu_test_poll( uint32_t tick )
{
    if( tick == 2U )
    {
        maxrtos_kernel_time_set( LATE_TIME );
    }

    if( EMU_RES[ R_FAILED_STEP ] != 0U )
    {
        return EMU_FAILED( "a long timeout did not outlast the release" );
    }

    if( EMU_RES[ R_DELAY_ENDED ] != 0U )
    {
        return EMU_FAILED( "a long delay ended early" );
    }

    if( ( EMU_RES[ R_PASSED ] == WAITS ) &&
        ( EMU_RES[ R_DELAY_STARTED ] != 0U ) )
    {
        return ( EMU_RES[ R_REJECTED ] == REJECTIONS )
                   ? EMU_PASS
                   : EMU_FAILED( "a negative timeout was accepted" );
    }

    return EMU_RUNNING;
}
