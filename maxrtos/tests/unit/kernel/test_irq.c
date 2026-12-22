/**
 * @file test_irq.c
 * @brief Unit tests for partition-owned interrupt lines.
 */

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include "test_support.h"
#include "maxrtos/kernel/irq.h"
#include "maxrtos/kernel/ipc_block.h"
#include "maxrtos/kernel/tick.h"

#define STACK_SIZE ( 128U )
#define LINE       ( 20U )
#define OTHER_LINE ( 21U )

static uint8_t s_stacks[ MAXRTOS_MAX_PROCESSES ][ STACK_SIZE ];
static size_t s_next_stack;
static maxrtos_partition_table_t s_table;

static void dummy_entry( void * arg )
{
    ( void ) arg;
}

static void setup( void )
{
    maxrtos_process_pool_init();
    maxrtos_irq_pool_init();
    maxrtos_kernel_tick_period_set( 1000U );
    maxrtos_kernel_tick_reset();
    assert( maxrtos_partition_table_init( &s_table ) == MAXRTOS_OK );
    s_next_stack = 0U;
    assert( maxrtos_irq_register( LINE, 0U ) == MAXRTOS_OK );
    assert( maxrtos_irq_register( OTHER_LINE, 1U ) == MAXRTOS_OK );
}

static maxrtos_process_id_t make_process( maxrtos_partition_id_t partition )
{
    maxrtos_process_id_t id;

    assert(
        maxrtos_process_create(
            s_stacks[ s_next_stack ],
            STACK_SIZE,
            partition,
            5U,
            dummy_entry,
            NULL,
            &id ) == MAXRTOS_OK );
    s_next_stack++;
    assert( maxrtos_partition_add_process( &s_table, id ) == MAXRTOS_OK );

    return id;
}

static bool enabled_in(
    maxrtos_irq_t irq,
    maxrtos_partition_id_t slot )
{
    size_t i;

    for( i = 0U; i < maxrtos_kernel_irq_count(); i++ )
    {
        maxrtos_irq_t found;
        bool enabled;

        assert( maxrtos_kernel_irq_line( i, slot, &found, &enabled ) );

        if( found == irq )
        {
            return enabled;
        }
    }

    assert( false );
    return false;
}

static maxrtos_status_t wait_on(
    maxrtos_irq_t irq,
    maxrtos_time_t timeout,
    maxrtos_process_id_t caller )
{
    maxrtos_process_id_t next;

    return maxrtos_kernel_irq_wait( irq, timeout, &s_table, caller, &next );
}

static maxrtos_status_t fire( maxrtos_irq_t irq )
{
    maxrtos_partition_id_t partition;

    return maxrtos_kernel_irq_fired( irq, &s_table, &partition );
}

static maxrtos_process_state_t state_of( maxrtos_process_id_t id )
{
    return maxrtos_process_get( id )->state;
}

static void test_register( void )
{
    setup();
    assert( maxrtos_irq_register( LINE, 1U ) == MAXRTOS_ERR_INVALID_STATE );
    assert( maxrtos_irq_register( 240U, 0U ) == MAXRTOS_ERR_INVALID_ARG );
    assert(
        maxrtos_irq_register( 1U, MAXRTOS_MAX_PARTITIONS ) ==
        MAXRTOS_ERR_INVALID_ARG );
}

static void test_wait_and_fire( void )
{
    maxrtos_process_id_t a;
    maxrtos_process_id_t b;

    setup();
    a = make_process( 0U );
    b = make_process( 0U );
    test_run_as( &s_table, a );

    assert( !enabled_in( LINE, 0U ) );
    assert( wait_on( LINE, MAXRTOS_TIMEOUT_INFINITE, a ) == MAXRTOS_PENDING );
    assert( state_of( a ) == MAXRTOS_PROCESS_STATE_BLOCKED );

    /* Only in the owner's slot. */
    assert( enabled_in( LINE, 0U ) );
    assert( !enabled_in( LINE, 1U ) );

    /* One waiter per line. */
    assert(
        wait_on( LINE, MAXRTOS_TIMEOUT_INFINITE, b ) ==
        MAXRTOS_ERR_INVALID_STATE );

    assert( fire( LINE ) == MAXRTOS_OK );
    assert( state_of( a ) == MAXRTOS_PROCESS_STATE_READY );
    assert( maxrtos_process_get( a )->ipc_result == MAXRTOS_OK );
    assert( !enabled_in( LINE, 0U ) );
}

static void test_foreign_and_unknown_lines( void )
{
    maxrtos_process_id_t a;

    setup();
    a = make_process( 0U );
    test_run_as( &s_table, a );

    assert( wait_on( OTHER_LINE, 0, a ) == MAXRTOS_ERR_INVALID_ID );
    assert( wait_on( 99U, 0, a ) == MAXRTOS_ERR_INVALID_ID );
    assert( fire( 99U ) == MAXRTOS_ERR_INVALID_ID );
}

static void test_fire_without_waiter_is_kept( void )
{
    maxrtos_process_id_t a;

    setup();
    a = make_process( 0U );
    test_run_as( &s_table, a );

    assert( wait_on( LINE, 0, a ) == MAXRTOS_ERR_TIMEOUT );
    assert( enabled_in( LINE, 0U ) );
    assert( fire( LINE ) == MAXRTOS_ERR_NOT_FOUND );
    assert( !enabled_in( LINE, 0U ) );
    assert( wait_on( LINE, MAXRTOS_TIMEOUT_INFINITE, a ) == MAXRTOS_OK );
    assert( wait_on( LINE, 0, a ) == MAXRTOS_ERR_TIMEOUT );
}

static void test_timeout( void )
{
    maxrtos_process_id_t a;

    setup();
    a = make_process( 0U );
    test_run_as( &s_table, a );

    assert( wait_on( LINE, 5000, a ) == MAXRTOS_PENDING );
    assert( maxrtos_ipc_expire_timeouts( &s_table, 6000 ) == 1U );
    assert( maxrtos_process_get( a )->ipc_result == MAXRTOS_ERR_TIMEOUT );

    /* Still armed: a late interrupt is not lost. */
    assert( enabled_in( LINE, 0U ) );
    assert( fire( LINE ) == MAXRTOS_ERR_NOT_FOUND );
}

static void test_release( void )
{
    maxrtos_process_id_t a;

    setup();
    a = make_process( 0U );
    test_run_as( &s_table, a );

    assert( wait_on( LINE, 0, a ) == MAXRTOS_ERR_TIMEOUT );
    assert( fire( LINE ) == MAXRTOS_ERR_NOT_FOUND );

    /* A restarted driver does not see its old interrupt. */
    maxrtos_kernel_irq_release_process( a );
    assert( wait_on( LINE, 0, a ) == MAXRTOS_ERR_TIMEOUT );

    maxrtos_kernel_irq_release_partition( 0U );
    assert( !enabled_in( LINE, 0U ) );
}

int main( void )
{
    test_register();
    test_wait_and_fire();
    test_foreign_and_unknown_lines();
    test_fire_without_waiter_is_kept();
    test_timeout();
    test_release();
    printf( "irq tests passed\n" );

    return 0;
}
