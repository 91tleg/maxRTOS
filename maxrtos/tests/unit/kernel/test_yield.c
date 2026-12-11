/**
 * @file test_yield.c
 * @brief Unit tests for the kernel-level voluntary yield decision.
 */

#include <assert.h>
#include <stdio.h>
#include <stddef.h>

#include "maxrtos/kernel/yield.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/process.h"

#define TEST_STACK_SIZE ( 128U )

static uint8_t s_stack_a[ TEST_STACK_SIZE ];
static uint8_t s_stack_b[ TEST_STACK_SIZE ];

static void dummy_entry( void * arg )
{
    ( void ) arg;
}

static maxrtos_process_id_t create_in_partition(
    uint8_t * stack,
    maxrtos_partition_id_t partition,
    uint8_t priority )
{
    maxrtos_process_id_t id;

    assert(
        maxrtos_process_create(
            stack,
            TEST_STACK_SIZE,
            partition,
            priority,
            dummy_entry,
            NULL,
            &id ) == MAXRTOS_OK );

    return id;
}

/* Yield from process id; return the id switched to, or
 * MAXRTOS_INVALID_PROCESS_ID if it keeps the CPU. */
static maxrtos_process_id_t yield_from(
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t id )
{
    maxrtos_process_control_block_t const * next =
        maxrtos_kernel_yield( table, maxrtos_process_get( id ) );

    return ( next == NULL ) ? MAXRTOS_INVALID_PROCESS_ID : next->id;
}

static void test_only_a_running_process_yields( void )
{
    maxrtos_partition_table_t table;
    maxrtos_process_id_t a;
    maxrtos_process_id_t b;

    maxrtos_process_pool_init();
    assert( maxrtos_partition_table_init( &table ) == MAXRTOS_OK );
    a = create_in_partition( s_stack_a, 0U, 5U );
    b = create_in_partition( s_stack_b, 0U, 5U );
    assert( maxrtos_partition_add_process( &table, a ) == MAXRTOS_OK );
    assert( maxrtos_partition_add_process( &table, b ) == MAXRTOS_OK );

    /* Both are READY. */
    assert( yield_from( &table, a ) == MAXRTOS_INVALID_PROCESS_ID );
    assert( maxrtos_process_get( b )->state == MAXRTOS_PROCESS_STATE_READY );

    printf( "test_only_a_running_process_yields: PASS\n" );
}

static void test_sole_process_keeps_the_cpu( void )
{
    maxrtos_partition_table_t table;
    maxrtos_process_id_t a;
    maxrtos_process_id_t running;

    maxrtos_process_pool_init();
    assert( maxrtos_partition_table_init( &table ) == MAXRTOS_OK );
    a = create_in_partition( s_stack_a, 0U, 5U );
    assert( maxrtos_partition_add_process( &table, a ) == MAXRTOS_OK );
    assert( maxrtos_partition_dispatch( &table, 0U, &running ) == MAXRTOS_OK );

    assert( yield_from( &table, a ) == MAXRTOS_INVALID_PROCESS_ID );
    assert( maxrtos_process_get( a )->state == MAXRTOS_PROCESS_STATE_RUNNING );
    assert( table.current_id[ 0 ] == a );

    printf( "test_sole_process_keeps_the_cpu: PASS\n" );
}

static void test_does_not_yield_to_a_lower_priority( void )
{
    maxrtos_partition_table_t table;
    maxrtos_process_id_t high;
    maxrtos_process_id_t low;
    maxrtos_process_id_t running;

    maxrtos_process_pool_init();
    assert( maxrtos_partition_table_init( &table ) == MAXRTOS_OK );
    high = create_in_partition( s_stack_a, 0U, 3U );
    low = create_in_partition( s_stack_b, 0U, 5U );
    assert( maxrtos_partition_add_process( &table, high ) == MAXRTOS_OK );
    assert( maxrtos_partition_add_process( &table, low ) == MAXRTOS_OK );
    assert( maxrtos_partition_dispatch( &table, 0U, &running ) == MAXRTOS_OK );
    assert( running == high );

    assert( yield_from( &table, high ) == MAXRTOS_INVALID_PROCESS_ID );
    assert( maxrtos_process_get( low )->state == MAXRTOS_PROCESS_STATE_READY );

    printf( "test_does_not_yield_to_a_lower_priority: PASS\n" );
}

static void test_yields_to_a_higher_priority( void )
{
    maxrtos_partition_table_t table;
    maxrtos_process_id_t high;
    maxrtos_process_id_t low;
    maxrtos_process_id_t running;

    maxrtos_process_pool_init();
    assert( maxrtos_partition_table_init( &table ) == MAXRTOS_OK );
    low = create_in_partition( s_stack_a, 0U, 5U );
    assert( maxrtos_partition_add_process( &table, low ) == MAXRTOS_OK );
    assert( maxrtos_partition_dispatch( &table, 0U, &running ) == MAXRTOS_OK );

    high = create_in_partition( s_stack_b, 0U, 3U );
    assert( maxrtos_partition_add_process( &table, high ) == MAXRTOS_OK );

    assert( yield_from( &table, low ) == high );
    assert( maxrtos_process_get( low )->state == MAXRTOS_PROCESS_STATE_READY );

    /* The yielder is queued, and runs once the other blocks. */
    assert(
        maxrtos_partition_block_and_dispatch( &table, 0U, high, &running ) ==
        MAXRTOS_OK );
    assert( running == low );

    printf( "test_yields_to_a_higher_priority: PASS\n" );
}

static void test_halted_partition_does_not_switch( void )
{
    maxrtos_partition_table_t table;
    maxrtos_process_id_t a;
    maxrtos_process_id_t b;
    maxrtos_process_id_t running;

    maxrtos_process_pool_init();
    assert( maxrtos_partition_table_init( &table ) == MAXRTOS_OK );
    a = create_in_partition( s_stack_a, 0U, 5U );
    b = create_in_partition( s_stack_b, 0U, 5U );
    assert( maxrtos_partition_add_process( &table, a ) == MAXRTOS_OK );
    assert( maxrtos_partition_add_process( &table, b ) == MAXRTOS_OK );
    assert( maxrtos_partition_dispatch( &table, 0U, &running ) == MAXRTOS_OK );

    table.halted[ 0 ] = true;
    assert( yield_from( &table, a ) == MAXRTOS_INVALID_PROCESS_ID );

    printf( "test_halted_partition_does_not_switch: PASS\n" );
}

/* Two equal-priority processes in one partition: each yield hands the
 * CPU to the other, and the yielder is queued behind it. */
static void test_yield_alternates_between_equal_priority_processes( void )
{
    maxrtos_partition_table_t table;
    maxrtos_process_id_t a;
    maxrtos_process_id_t b;
    maxrtos_process_id_t running;
    maxrtos_process_id_t next_id;
    int i;

    maxrtos_process_pool_init();
    assert( maxrtos_partition_table_init( &table ) == MAXRTOS_OK );

    a = create_in_partition( s_stack_a, 0U, 5U );
    b = create_in_partition( s_stack_b, 0U, 5U );
    assert( maxrtos_partition_add_process( &table, a ) == MAXRTOS_OK );
    assert( maxrtos_partition_add_process( &table, b ) == MAXRTOS_OK );

    /* Initial dispatch (what the frame tick does): a runs first. */
    assert( maxrtos_partition_dispatch( &table, 0U, &running ) == MAXRTOS_OK );
    assert( running == a );

    for( i = 0; i < 6; i++ )
    {
        maxrtos_process_id_t expected;

        expected = ( running == a ) ? b : a;

        next_id = yield_from( &table, running );
        assert( next_id == expected );
        assert( table.current_id[ 0 ] == expected );
        assert(
            maxrtos_process_get( expected )->state ==
            MAXRTOS_PROCESS_STATE_RUNNING );
        assert(
            maxrtos_process_get( running )->state ==
            MAXRTOS_PROCESS_STATE_READY );

        running = next_id;
    }

    printf( "test_yield_alternates_between_equal_priority_processes: PASS\n" );
}

/* Yield in one partition never touches another partition's state. */
static void test_yield_is_confined_to_its_partition( void )
{
    maxrtos_partition_table_t table;
    maxrtos_process_id_t a0;
    maxrtos_process_id_t a1;
    maxrtos_process_id_t b0;
    maxrtos_process_id_t running_b;
    maxrtos_process_id_t running_a;

    static uint8_t s_stack_c[ TEST_STACK_SIZE ];

    maxrtos_process_pool_init();
    assert( maxrtos_partition_table_init( &table ) == MAXRTOS_OK );

    a0 = create_in_partition( s_stack_a, 0U, 5U );
    a1 = create_in_partition( s_stack_b, 0U, 5U );
    b0 = create_in_partition( s_stack_c, 1U, 5U );
    assert( maxrtos_partition_add_process( &table, a0 ) == MAXRTOS_OK );
    assert( maxrtos_partition_add_process( &table, a1 ) == MAXRTOS_OK );
    assert( maxrtos_partition_add_process( &table, b0 ) == MAXRTOS_OK );

    assert(
        maxrtos_partition_dispatch( &table, 0U, &running_a ) == MAXRTOS_OK );
    assert(
        maxrtos_partition_dispatch( &table, 1U, &running_b ) == MAXRTOS_OK );
    assert( running_a == a0 );
    assert( running_b == b0 );

    assert( yield_from( &table, a0 ) == a1 );
    assert( table.current_id[ 1 ] == b0 );
    assert( maxrtos_process_get( b0 )->state == MAXRTOS_PROCESS_STATE_RUNNING );

    printf( "test_yield_is_confined_to_its_partition: PASS\n" );
}

/* Regression: after a process blocks and hands RUNNING to another one
 * (as blocking IPC does), the partition's current process must be the
 * new RUNNING process, or every later yield is rejected. */
static void test_yield_after_block_and_dispatch( void )
{
    maxrtos_partition_table_t table;
    maxrtos_process_id_t a;
    maxrtos_process_id_t b;
    maxrtos_process_id_t c;
    maxrtos_process_id_t running;
    maxrtos_process_id_t next_id;

    static uint8_t s_stack_c[ TEST_STACK_SIZE ];

    maxrtos_process_pool_init();
    assert( maxrtos_partition_table_init( &table ) == MAXRTOS_OK );

    a = create_in_partition( s_stack_a, 0U, 5U );
    b = create_in_partition( s_stack_b, 0U, 5U );
    c = create_in_partition( s_stack_c, 0U, 5U );
    assert( maxrtos_partition_add_process( &table, a ) == MAXRTOS_OK );
    assert( maxrtos_partition_add_process( &table, b ) == MAXRTOS_OK );
    assert( maxrtos_partition_add_process( &table, c ) == MAXRTOS_OK );
    assert( maxrtos_partition_dispatch( &table, 0U, &running ) == MAXRTOS_OK );
    assert( running == a );

    /* a blocks; b takes over and is recorded as current. */
    assert(
        maxrtos_partition_block_and_dispatch( &table, 0U, a, &next_id ) ==
        MAXRTOS_OK );
    assert( next_id == b );
    assert( table.current_id[ 0 ] == b );

    /* b yields to c, c yields back to b: a stays out (BLOCKED). */
    assert( yield_from( &table, b ) == c );
    assert( yield_from( &table, c ) == b );
    assert( maxrtos_process_get( a )->state == MAXRTOS_PROCESS_STATE_BLOCKED );

    printf( "test_yield_after_block_and_dispatch: PASS\n" );
}

int main( void )
{
    test_only_a_running_process_yields();
    test_sole_process_keeps_the_cpu();
    test_does_not_yield_to_a_lower_priority();
    test_yields_to_a_higher_priority();
    test_halted_partition_does_not_switch();
    test_yield_alternates_between_equal_priority_processes();
    test_yield_is_confined_to_its_partition();
    test_yield_after_block_and_dispatch();

    printf( "all yield tests passed\n" );

    return 0;
}
