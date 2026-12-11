/**
 * @file test_partition_data.c
 * @brief A partition's globals are zeroed, shared by its processes, kept
 *        across a restart and closed to other partitions.
 */

#include "harness.h"

enum
{
    C_CONTROL_INITIAL,
    C_PEER_SAW,
    C_SEND_OWN,
    C_RECEIVE_OWN,
    C_RECEIVED,
    C_SEND_OTHER,
    C_AUX_ENTRIES,
    C_NO_FAULT,
    C_AFTER_RESTART,
    C_APPLICATION_INITIAL,
    C_DONE
};

#define CONTROL_VALUE     ( 0x1234U )
#define APPLICATION_VALUE ( 0x5678U )
#define MESSAGE           ( 0xABCDU )

static volatile uint32_t s_control_value PARTITION_DATA_control;
static uint32_t s_control_sent PARTITION_DATA_control;
static uint32_t s_control_received PARTITION_DATA_control;
static volatile uint32_t s_application_value PARTITION_DATA_application;

static void control_main( void * arg )
{
    ( void ) arg;

    EMU_RES[ C_CONTROL_INITIAL ] = s_control_value;
    s_control_value = CONTROL_VALUE;

    for( ;; )
    {
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void control_aux( void * arg )
{
    ( void ) arg;

    EMU_RES[ C_AUX_ENTRIES ]++;

    if( EMU_RES[ C_AUX_ENTRIES ] == 1U )
    {
        while( s_control_value != CONTROL_VALUE )
        {
            ( void ) maxrtos_timed_wait( 0 );
        }

        EMU_RES[ C_PEER_SAW ] = s_control_value;

        s_control_sent = MESSAGE;
        EMU_RES[ C_SEND_OWN ] = ( uint32_t ) maxrtos_queue_port_send(
            PORT_ID_qa, &s_control_sent, sizeof( s_control_sent ), 0 );
        EMU_RES[ C_RECEIVE_OWN ] = ( uint32_t ) maxrtos_queue_port_receive(
            PORT_ID_qa, &s_control_received, sizeof( s_control_received ), 0 );
        EMU_RES[ C_RECEIVED ] = s_control_received;

        /* The kernel must not read the other partition's memory for us. */
        EMU_RES[ C_SEND_OTHER ] = ( uint32_t ) maxrtos_queue_port_send(
            PORT_ID_qa,
            ( void const * ) &s_application_value,
            sizeof( uint32_t ),
            0 );

        s_application_value = 0xDEADU; /* MemManage fault */
        EMU_RES[ C_NO_FAULT ] = 1U;
    }
    else
    {
        EMU_RES[ C_AFTER_RESTART ] = s_control_value;
        EMU_RES[ C_DONE ] = 1U;
    }

    for( ;; )
    {
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void application_main( void * arg )
{
    ( void ) arg;

    EMU_RES[ C_APPLICATION_INITIAL ] = s_application_value;
    s_application_value = APPLICATION_VALUE;

    for( ;; )
    {
        ( void ) maxrtos_timed_wait( 0 );
    }
}

void emu_test_early( void )
{
    s_control_value = 0xFFFFFFFFU;
    s_application_value = 0xFFFFFFFFU;
}

void emu_test_setup( void )
{
    EMU_RES[ C_CONTROL_INITIAL ] = 1U;
    EMU_RES[ C_APPLICATION_INITIAL ] = 1U;

    EMU_CREATE( control_main, PARTITION_ID_control, control_main );
    EMU_CREATE( control_aux, PARTITION_ID_control, control_aux );
    EMU_CREATE( application_main, PARTITION_ID_application, application_main );
}

int emu_test_poll( uint32_t tick )
{
    if( tick < 40U )
    {
        return EMU_RUNNING;
    }

    if( ( EMU_RES[ C_CONTROL_INITIAL ] != 0U ) ||
        ( EMU_RES[ C_APPLICATION_INITIAL ] != 0U ) )
    {
        return EMU_FAILED( "a partition global did not start at zero" );
    }

    if( EMU_RES[ C_PEER_SAW ] != CONTROL_VALUE )
    {
        return EMU_FAILED( "processes of a partition do not share globals" );
    }

    if( ( EMU_RES[ C_SEND_OWN ] != ( uint32_t ) MAXRTOS_OK ) ||
        ( EMU_RES[ C_RECEIVE_OWN ] != ( uint32_t ) MAXRTOS_OK ) ||
        ( EMU_RES[ C_RECEIVED ] != MESSAGE ) )
    {
        return EMU_FAILED( "the kernel refused a partition's own global" );
    }

    if( EMU_RES[ C_SEND_OTHER ] != ( uint32_t ) MAXRTOS_ERR_INVALID_ARG )
    {
        return EMU_FAILED( "the kernel read another partition's global" );
    }

    if( ( EMU_RES[ C_NO_FAULT ] != 0U ) || ( EMU_RES[ C_AUX_ENTRIES ] != 2U ) )
    {
        return EMU_FAILED( "writing another partition's global did not fault" );
    }

    if( ( EMU_RES[ C_DONE ] != 1U ) ||
        ( EMU_RES[ C_AFTER_RESTART ] != CONTROL_VALUE ) )
    {
        return EMU_FAILED( "a global changed across a process restart" );
    }

    if( s_application_value != APPLICATION_VALUE )
    {
        return EMU_FAILED( "the application's global is wrong" );
    }

    return EMU_PASS;
}
