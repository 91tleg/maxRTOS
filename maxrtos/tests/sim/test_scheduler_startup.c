/**
 * @file test_scheduler_startup.c
 * @brief maxrtos_scheduler_start() and the first dispatch.
 *
 * Verifies
 * - Every READY process created before start is registered with
 *   its partition and gets to run.
 * - Processes that are not READY (suspended) are never run.
 * - The major frame starts at tick zero with the first slot's
 *   partition, and that partition's memory is mapped before
 *   any of its code executes.
 * - Starting with no runnable process stops safely and says why.
 * - A first slot with nothing to run idles until the next one.
 */

#include "sim_system.h"
#include "sim_test.h"

#include "maxrtos/arch/cortex_m7/context_switch.h"
#include "maxrtos/arch/cortex_m7/systick.h"
#include "maxrtos/kernel/process.h"
#include "maxrtos/kernel/tick.h"

static volatile uint32_t s_ran[ 8 ];
static volatile uint32_t s_first_region_valid;

#define RUNNER( n_ )                                                           \
    static void runner_##n_( void * arg )                                      \
    {                                                                          \
        ( void ) arg;                                                          \
        for( ;; )                                                              \
        {                                                                      \
            s_ran[ n_ ]++;                                                     \
            maxrtos_yield();                                                   \
        }                                                                      \
    }

#include "maxrtos/yield.h"

RUNNER( 0 )
RUNNER( 1 )
RUNNER( 2 )
RUNNER( 3 )

static void reset_counters( void )
{
    unsigned i;

    for( i = 0U; i < 8U; i++ )
    {
        s_ran[ i ] = 0U;
    }
}

static void test_all_created_processes_are_registered_and_run( void )
{
    sim_system_spec_t spec;

    reset_counters();
    sim_spec_two_partitions( &spec, runner_0, runner_2 );
    spec.partition[ 0 ].process_count = 2U;
    spec.partition[ 0 ].process[ 1 ].entry = runner_1;
    spec.partition[ 0 ].process[ 1 ].priority = 5U;
    spec.partition[ 1 ].process_count = 2U;
    spec.partition[ 1 ].process[ 1 ].entry = runner_3;
    spec.partition[ 1 ].process[ 1 ].priority = 5U;

    sim_build( &spec );
    SIM_REQUIRE( sim_start( 200U ) );

    SIM_EXPECT( s_ran[ 0 ] > 0U );
    SIM_EXPECT( s_ran[ 1 ] > 0U );
    SIM_EXPECT( s_ran[ 2 ] > 0U );
    SIM_EXPECT( s_ran[ 3 ] > 0U );
    SIM_EXPECT_EQ( sim_model_violations(), 0U );
    sim_shutdown();
}

static void test_suspended_process_is_never_run( void )
{
    sim_system_spec_t spec;
    sim_system_t * sys;

    reset_counters();
    sim_spec_two_partitions( &spec, runner_0, runner_2 );
    spec.partition[ 0 ].process_count = 2U;
    spec.partition[ 0 ].process[ 1 ].entry = runner_1;
    spec.partition[ 0 ].process[ 1 ].priority = 5U;

    sim_build( &spec );
    sys = sim_system();

    /* Created but administratively stopped before the scheduler starts. */
    SIM_REQUIRE_EQ(
        maxrtos_process_set_state(
            sys->process_id[ 0 ][ 1 ], MAXRTOS_PROCESS_STATE_SUSPENDED ),
        MAXRTOS_OK );

    SIM_REQUIRE( sim_start( 200U ) );

    SIM_EXPECT( s_ran[ 0 ] > 0U );
    SIM_EXPECT( s_ran[ 2 ] > 0U );
    SIM_EXPECT_EQ( s_ran[ 1 ], 0U );
    sim_shutdown();
}

static void probe_entry( void * arg )
{
    ( void ) arg;

    /* Runs in partition 0's first slot: its own memory must already be
     * accessible. Reads through the MPU as unprivileged code. */
    {
        sim_system_t * sys = sim_system();
        uint32_t value;

        s_first_region_valid =
            sim_read32( sys->domain_base[ 0 ], &value ) ? 1U : 2U;
    }

    for( ;; )
    {
        maxrtos_yield();
    }
}

static void test_first_dispatch_maps_the_first_partitions_memory( void )
{
    sim_system_spec_t spec;
    sim_system_t * sys;
    uint32_t base;
    uint32_t size;
    uint32_t access;

    s_first_region_valid = 0U;
    sim_spec_two_partitions( &spec, probe_entry, runner_2 );
    sim_build( &spec );
    sys = sim_system();

    SIM_REQUIRE( sim_start( 3U ) );

    /* The very first code that ran in partition 0 could read its domain. */
    SIM_EXPECT_EQ( s_first_region_valid, 1U );

    /* The partition slot (MPU region 8) describes partition 0's domain. */
    SIM_REQUIRE( sim_mpu_region_info( 8U, &base, &size, &access ) );
    SIM_EXPECT_EQ( base, sys->domain_base[ 0 ] );
    SIM_EXPECT_EQ( size, sys->domain_size[ 0 ] );
    sim_shutdown();
}

static void test_frame_begins_at_tick_zero_with_the_first_slot( void )
{
    sim_system_spec_t spec;

    reset_counters();
    sim_spec_two_partitions( &spec, runner_0, runner_2 );
    sim_build( &spec );

    /* Time spent before the scheduler starts does not count. */
    maxrtos_kernel_tick_reset();
    SIM_REQUIRE( sim_start( 20U ) );

    SIM_EXPECT_EQ(
        sim_partition_at_tick( 0U ), 0 ); /* first slot: partition 0 */
    SIM_EXPECT_EQ( sim_partition_at_tick( 4U ), 0 );
    SIM_EXPECT_EQ( sim_partition_at_tick( 5U ), 1 );
    SIM_EXPECT_EQ( maxrtos_kernel_time_now(), SIM_TICKS( sim_tick() ) );
    sim_shutdown();
}

static void test_tick_before_start_is_ignored( void )
{
    sim_system_spec_t spec;

    sim_spec_two_partitions( &spec, runner_0, runner_2 );
    sim_build( &spec );

    maxrtos_arch_systick();

    SIM_EXPECT( maxrtos_arch_get_next_pcb() == NULL );
    SIM_EXPECT_EQ( maxrtos_kernel_time_now(), 0 );
    sim_shutdown();
}

static void test_an_empty_first_slot_idles( void )
{
    sim_system_spec_t spec;

    reset_counters();
    sim_spec_two_partitions( &spec, runner_0, runner_2 );
    spec.partition[ 0 ].process_count = 0U;
    sim_build( &spec );

    SIM_REQUIRE( sim_start( 20U ) );

    SIM_EXPECT( !sim_halted() );
    SIM_EXPECT( s_ran[ 2 ] > 0U );
    SIM_EXPECT_EQ( sim_partition_at_tick( 5U ), 1 );
    SIM_EXPECT_EQ( sim_model_violations(), 0U );
    sim_shutdown();
}

static void test_start_without_runnable_processes_stops_safely( void )
{
    sim_system_spec_t spec;

    sim_spec_two_partitions( &spec, runner_0, runner_2 );
    spec.partition[ 0 ].process_count = 0U;
    spec.partition[ 1 ].process_count = 0U;
    sim_build( &spec );

    SIM_EXPECT( !sim_start( 10U ) );
    SIM_EXPECT( sim_halted() );
    SIM_EXPECT( sim_halt_reason() != NULL );
    SIM_EXPECT_EQ( sim_tick(), 0U ); /* it never got as far as running */
    sim_shutdown();
}

static sim_case_t const s_cases[] = {
    SIM_CASE(
        test_all_created_processes_are_registered_and_run,
        "All created READY processes are registered and run" ),
    SIM_CASE(
        test_suspended_process_is_never_run,
        "A suspended process is not registered and never runs" ),
    SIM_CASE(
        test_first_dispatch_maps_the_first_partitions_memory,
        "The first partition's memory is mapped before its code runs" ),
    SIM_CASE(
        test_frame_begins_at_tick_zero_with_the_first_slot,
        "The major frame starts at tick zero with the first slot" ),
    SIM_CASE(
        test_tick_before_start_is_ignored,
        "A tick before the scheduler starts is ignored" ),
    SIM_CASE(
        test_an_empty_first_slot_idles,
        "A first slot with nothing to run idles" ),
    SIM_CASE(
        test_start_without_runnable_processes_stops_safely,
        "No runnable process: safe stop with a reason" ),
};

int main(
    int argc,
    char ** argv )
{
    int status = sim_run_suite(
        "scheduler_startup",
        s_cases,
        sizeof( s_cases ) / sizeof( s_cases[ 0 ] ),
        argc,
        argv );

    sim_shutdown();

    return status;
}
