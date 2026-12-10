/**
 * @file test_idle_wait.c
 * @brief Blocking with nothing else READY: each partition has one process.
 *
 * An unsignalled semaphore wait lasts its whole timeout, and an infinite queue
 * receive is ended by a message from the other partition.
 */

#include "harness.h"
#include "maxrtos/semaphore.h"
#include "maxrtos/kernel/semaphore.h"
#include "maxrtos/timing.h"

enum
{
    C_ROUNDS,
    C_BAD_WAIT,
    C_TOO_SHORT,
    C_BAD_RECEIVE,
    C_BAD_SEND
};

#define SEM_ID     ( 0U )
#define TIMEOUT    EMU_TICKS( 3U )
#define SEND_EVERY EMU_TICKS( 20U )
#define MIN_ROUNDS ( 10U )

static void control_main( void * arg )
{
    uint32_t expected = 0U;

    ( void ) arg;

    for( ;; )
    {
        maxrtos_time_t before;
        uint32_t message = 0U;

        before = maxrtos_get_time();

        if( maxrtos_semaphore_wait( SEM_ID, TIMEOUT ) != MAXRTOS_ERR_TIMEOUT )
        {
            EMU_RES[ C_BAD_WAIT ]++;
        }

        /* The tick the call fell in does not count. */
        if( ( maxrtos_get_time() - before ) < ( TIMEOUT + EMU_TICKS( 1U ) ) )
        {
            EMU_RES[ C_TOO_SHORT ]++;
        }

        if( ( maxrtos_queue_port_receive(
                  PORT_ID_qb,
                  &message,
                  sizeof( message ),
                  MAXRTOS_TIMEOUT_INFINITE ) != MAXRTOS_OK ) ||
            ( message != expected ) )
        {
            EMU_RES[ C_BAD_RECEIVE ]++;
        }

        expected++;
        EMU_RES[ C_ROUNDS ]++;
    }
}

static void application_main( void * arg )
{
    uint32_t message = 0U;

    ( void ) arg;

    for( ;; )
    {
        ( void ) maxrtos_timed_wait( SEND_EVERY );

        if( maxrtos_queue_port_send(
                PORT_ID_qb, &message, sizeof( message ), 0 ) != MAXRTOS_OK )
        {
            EMU_RES[ C_BAD_SEND ]++;
        }

        message++;
    }
}

void emu_test_setup( void )
{
    maxrtos_semaphore_id_t id;

    if( ( maxrtos_semaphore_create( PARTITION_ID_control, 0U, 1U, &id ) !=
          MAXRTOS_OK ) ||
        ( id != SEM_ID ) )
    {
        emu_fail_reason = "semaphore create failed";
        for( ;; )
        {
        }
    }

    EMU_CREATE( control_main, PARTITION_ID_control, control_main );
    EMU_CREATE( application_main, PARTITION_ID_application, application_main );
}

int emu_test_poll( uint32_t tick )
{
    ( void ) tick;

    if( EMU_RES[ C_BAD_WAIT ] != 0U )
    {
        return EMU_FAILED( "an unsignalled wait did not time out" );
    }

    if( EMU_RES[ C_TOO_SHORT ] != 0U )
    {
        return EMU_FAILED( "a wait returned before its timeout" );
    }

    if( EMU_RES[ C_BAD_RECEIVE ] != 0U )
    {
        return EMU_FAILED( "the blocked receive did not get the message" );
    }

    if( EMU_RES[ C_BAD_SEND ] != 0U )
    {
        return EMU_FAILED( "a send failed" );
    }

    return ( EMU_RES[ C_ROUNDS ] >= MIN_ROUNDS ) ? EMU_PASS : EMU_RUNNING;
}
