/**
 * @file test_process_yield.c
 * @brief Yield alternates equal priority processes and never crosses a
 *        partition.
 */

#include "sim_system.h"
#include "sim_test.h"

#include "maxrtos/timing.h"

#define TRACE_LENGTH ( 400U )

static volatile uint8_t s_trace[ TRACE_LENGTH ];
static volatile uint32_t s_trace_length;
static volatile uint32_t s_count[ 4 ];

static void record( uint8_t who )
{
    if( s_trace_length < TRACE_LENGTH )
    {
        s_trace[ s_trace_length++ ] = who;
    }
}

static void tracer_a( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        record( 'A' );
        s_count[ 0 ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}
static void tracer_b( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        record( 'B' );
        s_count[ 1 ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}
static void counter_c( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        s_count[ 2 ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}
static void counter_d( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        s_count[ 3 ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void reset( void )
{
    unsigned i;

    s_trace_length = 0U;

    for( i = 0U; i < 4U; i++ )
    {
        s_count[ i ] = 0U;
    }
}

/* A process records twice in a row only if a tick lands between its record
 * and its yield. */
static void test_equal_priority_processes_alternate( void )
{
    sim_system_spec_t spec;
    uint32_t i;
    uint32_t repeats = 0U;
    uint32_t longest_run = 1U;
    uint32_t run = 1U;
    uint32_t partition_0_ticks = 0U;
    uint32_t t;
    uint32_t skew;

    reset();
    sim_spec_two_partitions( &spec, tracer_a, counter_c );
    spec.partition[ 0 ].process_count = 2U;
    spec.partition[ 0 ].process[ 1 ].entry = tracer_b;
    spec.partition[ 0 ].process[ 1 ].priority = 5U;
    sim_build( &spec );

    SIM_REQUIRE( sim_start( 400U ) );
    SIM_REQUIRE( s_trace_length >= 100U );

    for( i = 1U; i < s_trace_length; i++ )
    {
        if( s_trace[ i ] == s_trace[ i - 1U ] )
        {
            repeats++;
            run++;

            if( run > longest_run )
            {
                longest_run = run;
            }
        }
        else
        {
            run = 1U;
        }
    }

    for( t = 0U; t < sim_tick(); t++ )
    {
        if( sim_partition_at_tick( t ) == 0 )
        {
            partition_0_ticks++;
        }
    }

    SIM_EXPECT( longest_run <= 2U );
    SIM_EXPECT( repeats <= partition_0_ticks );

    /* Counts differ only by the iteration in flight. */
    skew = ( s_count[ 0 ] > s_count[ 1 ] ) ? ( s_count[ 0 ] - s_count[ 1 ] )
                                           : ( s_count[ 1 ] - s_count[ 0 ] );
    SIM_EXPECT( skew <= 2U );
    SIM_EXPECT( s_count[ 0 ] > 1000U );
    sim_shutdown();
}

static void test_yield_does_not_move_time_between_partitions( void )
{
    sim_system_spec_t spec;
    uint32_t t;
    uint32_t partition_1_ticks = 0U;

    reset();
    sim_spec_two_partitions( &spec, counter_c, counter_d );
    sim_build( &spec );

    /* With no peer, partition 0 keeps its whole slot. */
    SIM_REQUIRE( sim_start( 160U ) );

    for( t = 0U; t < 160U; t++ )
    {
        int32_t partition = sim_partition_at_tick( t );

        SIM_REQUIRE_EQ( partition, ( t % 8U ) < 5U ? 0 : 1 );

        if( partition == 1 )
        {
            partition_1_ticks++;
        }
    }

    SIM_EXPECT_EQ( partition_1_ticks, 60U ); /* 3 of every 8 */
    sim_shutdown();
}

static void test_lone_process_can_yield_indefinitely( void )
{
    sim_system_spec_t spec;

    reset();
    sim_spec_two_partitions( &spec, counter_c, counter_d );
    sim_build( &spec );

    SIM_REQUIRE( sim_start( 200U ) );

    SIM_EXPECT( s_count[ 2 ] > 1000U );
    SIM_EXPECT( s_count[ 3 ] > 500U );
    SIM_EXPECT( !sim_halted() );
    SIM_EXPECT_EQ( sim_model_violations(), 0U );
    sim_shutdown();
}

static sim_case_t const s_cases[] = {
    SIM_CASE(
        test_equal_priority_processes_alternate,
        "Equal-priority peers alternate on yield; no starvation, repeats "
        "bounded by ticks" ),
    SIM_CASE(
        test_yield_does_not_move_time_between_partitions,
        "Yield does not shift time across a partition boundary" ),
    SIM_CASE(
        test_lone_process_can_yield_indefinitely,
        "A lone process can yield indefinitely without stalling" ),
};

int main(
    int argc,
    char ** argv )
{
    int status = sim_run_suite(
        "process_yield",
        s_cases,
        sizeof( s_cases ) / sizeof( s_cases[ 0 ] ),
        argc,
        argv );

    sim_shutdown();

    return status;
}
