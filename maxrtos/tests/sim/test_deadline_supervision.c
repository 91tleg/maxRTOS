/**
 * @file test_deadline_supervision.c
 * @brief Periodic release and deadline supervision.
 *
 * Partition 0 has ticks 0-4 of each frame, partition 1 ticks 5-7.
 */

#include "sim_system.h"
#include "sim_test.h"

#include "maxrtos/kernel/process.h"
#include "maxrtos/kernel/queue_port.h"
#include "maxrtos/queue_port.h"
#include "maxrtos/timing.h"

#define FRAME ( 8U )

static volatile uint32_t s_releases;
static volatile uint32_t s_release_tick[ 64 ];
static volatile uint32_t s_attempts;
static volatile uint32_t s_other_progress;
static volatile uint32_t s_peer_progress;

static void reset( void )
{
    unsigned i;

    s_releases = 0U;
    s_attempts = 0U;
    s_other_progress = 0U;
    s_peer_progress = 0U;

    for( i = 0U; i < 64U; i++ )
    {
        s_release_tick[ i ] = 0U;
    }
}

static void note_release( void )
{
    if( s_releases < 64U )
    {
        s_release_tick[ s_releases ] = sim_tick();
    }

    s_releases++;
}

static void bystander( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        s_other_progress++;
        sim_cpu_work( 100U );
    }
}

static maxrtos_process_control_block_t * process(
    unsigned partition,
    unsigned index )
{
    return maxrtos_process_get(
        sim_system()->process_id[ partition ][ index ] );
}

static void punctual( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        note_release();
        sim_cpu_work( SIM_CYCLES_PER_TICK / 4U );

        if( maxrtos_periodic_wait() != MAXRTOS_OK )
        {
            break;
        }
    }

    for( ;; )
    {
        ( void ) maxrtos_timed_wait( 0 );
    }
}

/* Never completes its release. */
static void overrunner( void * arg )
{
    ( void ) arg;
    s_attempts++;
    note_release();

    for( ;; )
    {
        sim_cpu_work( 100U );
    }
}

static void build_periodic(
    void ( *entry )( void * ),
    uint32_t period,
    uint32_t capacity )
{
    sim_system_spec_t spec;

    sim_spec_two_partitions( &spec, entry, bystander );
    spec.partition[ 0 ].process[ 0 ].period = period;
    spec.partition[ 0 ].process[ 0 ].time_capacity = capacity;
    sim_build( &spec );
}

static void test_periodic_release_is_exact( void )
{
    uint32_t i;
    uint32_t frames = 40U;

    reset();
    build_periodic( punctual, FRAME, 5U );
    SIM_REQUIRE( sim_start( frames * FRAME ) );

    SIM_REQUIRE( s_releases >= frames - 1U );

    for( i = 0U; i < frames - 1U; i++ )
    {
        /* Woken on the release tick exactly. */
        SIM_REQUIRE_EQ( s_release_tick[ i ], i * FRAME );
    }

    SIM_EXPECT_EQ( process( 0U, 0U )->deadline_misses, 0U );
    sim_shutdown();
}

static void test_completing_within_the_capacity_never_misses( void )
{
    reset();
    build_periodic( punctual, FRAME, 3U );
    SIM_REQUIRE( sim_start( 200U * FRAME ) );

    SIM_EXPECT( s_releases >= 199U );
    SIM_EXPECT_EQ( process( 0U, 0U )->deadline_misses, 0U );
    SIM_EXPECT( s_other_progress > 100U );
    SIM_EXPECT( !sim_halted() );
    sim_shutdown();
}

static void test_an_overrun_is_detected_and_the_process_restarted( void )
{
    uint32_t misses;

    reset();
    build_periodic( overrunner, FRAME, 3U );
    SIM_REQUIRE( sim_start( 20U * FRAME ) );

    misses = process( 0U, 0U )->deadline_misses;

    /* One miss and restart per release. */
    SIM_EXPECT( misses >= 19U );
    SIM_EXPECT( misses <= 20U );
    SIM_EXPECT( s_attempts >= misses );
    SIM_EXPECT_EQ( s_release_tick[ 0 ], 0U );
    SIM_EXPECT_EQ( s_release_tick[ 1 ], FRAME );
    SIM_EXPECT_EQ( s_release_tick[ 2 ], 2U * FRAME );

    SIM_EXPECT( s_other_progress > 100U );
    SIM_EXPECT( !sim_halted() );
    sim_shutdown();
}

static volatile uint32_t s_late_once;
static volatile uint32_t s_work_cycles;
static void * volatile s_arg;
static uint32_t s_marker;

/* Overruns its first release only. */
static void late_once( void * arg )
{
    s_arg = arg;

    if( s_late_once != 0U )
    {
        s_late_once = 0U;

        /* Small steps: the simulator finishes a step even across a restart. */
        for( ;; )
        {
            sim_cpu_work( 100U );
        }
    }

    for( ;; )
    {
        note_release();
        sim_cpu_work( s_work_cycles );
        ( void ) maxrtos_periodic_wait();
    }
}

static void check_one_miss(
    uint32_t capacity,
    uint32_t work_cycles )
{
    sim_system_spec_t spec;

    reset();
    s_late_once = 1U;
    s_work_cycles = work_cycles;
    s_arg = NULL;

    sim_spec_two_partitions( &spec, late_once, bystander );
    spec.partition[ 0 ].process[ 0 ].arg = &s_marker;
    spec.partition[ 0 ].process[ 0 ].period = FRAME;
    spec.partition[ 0 ].process[ 0 ].time_capacity = capacity;
    sim_build( &spec );

    SIM_REQUIRE( sim_start( 20U * FRAME ) );

    SIM_EXPECT_EQ( process( 0U, 0U )->deadline_misses, 1U );
    SIM_EXPECT( s_releases >= 18U );
    SIM_EXPECT( s_arg == &s_marker ); /* restarted with its argument */
    SIM_EXPECT( !sim_halted() );
    sim_shutdown();
}

static void test_one_late_release_causes_one_miss( void )
{
    check_one_miss( 1U, SIM_CYCLES_PER_TICK / 4U );
    check_one_miss( 4U, 2U * SIM_CYCLES_PER_TICK );
}

static void test_the_deadline_is_wall_clock_not_a_cpu_budget( void )
{
    sim_system_spec_t spec;

    reset();

    /* Its partition is not scheduled before the 3-tick deadline. */
    sim_spec_two_partitions( &spec, bystander, punctual );
    spec.partition[ 1 ].process[ 0 ].period = FRAME;
    spec.partition[ 1 ].process[ 0 ].time_capacity = 3U;
    sim_build( &spec );

    SIM_REQUIRE( sim_start( 30U * FRAME ) );

    /* Missed without ever running for 3 ticks. */
    SIM_EXPECT( process( 1U, 0U )->deadline_misses >= 1U );
    SIM_EXPECT( s_other_progress > 100U );
    sim_shutdown();
}

static void test_halt_on_a_miss_stops_only_that_partition( void )
{
    sim_system_spec_t spec;
    uint32_t t;
    uint32_t frozen;

    reset();
    sim_spec_two_partitions( &spec, overrunner, bystander );
    spec.partition[ 0 ].process[ 0 ].period = FRAME;
    spec.partition[ 0 ].process[ 0 ].time_capacity = 3U;
    spec.partition[ 0 ].action[ MAXRTOS_FAULT_DEADLINE_EXCEEDED ] =
        MAXRTOS_HM_ACTION_HALT_PARTITION;
    sim_build( &spec );

    SIM_REQUIRE( sim_start( 6U ) );
    frozen = s_attempts;
    SIM_REQUIRE( sim_run( 14U * FRAME ) );

    SIM_EXPECT_EQ( s_attempts, frozen ); /* not restarted */
    SIM_EXPECT_EQ( process( 0U, 0U )->deadline_misses, 1U );

    for( t = 8U; t < sim_tick(); t++ )
    {
        if( ( t % FRAME ) < 5U )
        {
            SIM_REQUIRE_EQ( sim_partition_at_tick( t ), SIM_IDLE ); /* halted */
        }
        else
        {
            SIM_REQUIRE_EQ( sim_partition_at_tick( t ), 1 ); /* untouched */
        }
    }

    SIM_EXPECT( s_other_progress > 100U );
    SIM_EXPECT( !sim_halted() );
    sim_shutdown();
}

static volatile uint32_t s_wait_returned;

static void blocked_receiver( void * arg )
{
    uint32_t value = 0U;

    ( void ) arg;
    s_attempts++;

    /* Waits for a message that never comes. */
    if( maxrtos_queue_port_receive(
            sim_system()->port_id[ 0 ],
            &value,
            sizeof( value ),
            MAXRTOS_TIMEOUT_INFINITE ) == MAXRTOS_OK )
    {
        s_wait_returned++;
    }

    for( ;; )
    {
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void peer( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        s_peer_progress++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void test_a_blocked_process_that_misses_is_restarted_off_the_wait_list(
    void )
{
    sim_system_spec_t spec;

    reset();
    s_wait_returned = 0U;
    sim_spec_two_partitions( &spec, blocked_receiver, bystander );
    spec.partition[ 0 ].process_count = 2U;
    spec.partition[ 0 ].process[ 0 ].time_capacity =
        6U; /* aperiodic, 6-tick deadline */
    spec.partition[ 0 ].process[ 1 ].entry = peer;
    spec.partition[ 0 ].process[ 1 ].priority = 5U;
    spec.port_count = 1U;
    spec.port[ 0 ].message_size = 4U;
    spec.port[ 0 ].capacity = 4U;
    spec.port[ 0 ].sender_mask = 0x3U;
    spec.port[ 0 ].receiver_mask = 0x3U;
    sim_build( &spec );

    SIM_REQUIRE( sim_start( 10U * FRAME ) );

    /* Missed while blocked, restarted, and blocked again. */
    SIM_EXPECT( process( 0U, 0U )->deadline_misses >= 2U );
    SIM_EXPECT( s_attempts >= 2U );
    SIM_EXPECT_EQ( s_wait_returned, 0U );

    /* Never on the wait list twice. */
    {
        maxrtos_queue_port_status_t port_status;

        SIM_REQUIRE_EQ(
            maxrtos_kernel_queue_port_get_status(
                sim_system()->port_id[ 0 ],
                sim_system()->process_id[ 0 ][ 0 ],
                &port_status ),
            MAXRTOS_OK );
        SIM_EXPECT( port_status.waiting_receivers <= 1U );
    }
    SIM_EXPECT( s_peer_progress > 50U );
    sim_shutdown();
}

static void test_the_cpu_idles_while_a_lone_process_waits_for_its_release(
    void )
{
    uint32_t frame;
    uint32_t t;
    uint32_t idle_ticks = 0U;

    reset();
    build_periodic( punctual, FRAME, 5U );
    SIM_REQUIRE( sim_start( 30U * FRAME ) );

    for( frame = 1U; frame < 29U; frame++ )
    {
        /* While it waits, its slot idles. */
        for( t = 1U; t < 5U; t++ )
        {
            SIM_REQUIRE_EQ(
                sim_partition_at_tick( frame * FRAME + t ), SIM_IDLE );
            idle_ticks++;
        }

        SIM_REQUIRE_EQ( sim_partition_at_tick( frame * FRAME ), 0 );
        SIM_REQUIRE_EQ( sim_partition_at_tick( frame * FRAME + 5U ), 1 );
    }

    SIM_EXPECT( idle_ticks > 100U );
    SIM_EXPECT( s_other_progress > 100U );
    sim_shutdown();
}

static void test_a_slot_with_nothing_ready_does_not_run_the_previous_partition(
    void )
{
    sim_system_spec_t spec;
    uint32_t t;
    uint32_t checked = 0U;

    reset();

    /* On alternate frames it is still waiting when its slot starts. */
    sim_spec_two_partitions( &spec, bystander, punctual );
    spec.partition[ 1 ].process[ 0 ].period = 2U * FRAME;
    spec.partition[ 1 ].process[ 0 ].time_capacity = 2U * FRAME;
    sim_build( &spec );

    SIM_REQUIRE( sim_start( 20U * FRAME ) );

    /* Ticks 13-15, 29-31, ...: only idle may run. */
    for( t = 13U; ( t + 2U ) < sim_tick(); t += 2U * FRAME )
    {
        SIM_REQUIRE_EQ( sim_partition_at_tick( t ), SIM_IDLE );
        SIM_REQUIRE_EQ( sim_partition_at_tick( t + 1U ), SIM_IDLE );
        SIM_REQUIRE_EQ( sim_partition_at_tick( t + 2U ), SIM_IDLE );
        checked++;
    }

    SIM_EXPECT( checked >= 4U );
    SIM_EXPECT( s_releases >= 8U );
    sim_shutdown();
}

static void memory_faulter( void * arg )
{
    ( void ) arg;
    s_attempts++;
    ( void ) sim_write32( SIM_KERNEL_GUARD, 1U );

    for( ;; )
    {
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void test_a_deadline_miss_has_its_own_policy( void )
{
    sim_system_spec_t spec;

    /* Misses restart, memory faults halt. */
    reset();
    sim_spec_two_partitions( &spec, overrunner, bystander );
    spec.partition[ 0 ].process[ 0 ].period = FRAME;
    spec.partition[ 0 ].process[ 0 ].time_capacity = 3U;
    spec.partition[ 0 ].action[ MAXRTOS_FAULT_MEMORY_ACCESS ] =
        MAXRTOS_HM_ACTION_HALT_PARTITION;
    spec.partition[ 0 ].action[ MAXRTOS_FAULT_DEADLINE_EXCEEDED ] =
        MAXRTOS_HM_ACTION_RESTART_PROCESS;
    sim_build( &spec );

    SIM_REQUIRE( sim_start( 12U * FRAME ) );
    SIM_EXPECT( s_attempts >= 8U ); /* restarted repeatedly, never halted */
    sim_shutdown();

    /* And a memory fault still halts. */
    reset();
    sim_spec_two_partitions( &spec, memory_faulter, bystander );
    spec.partition[ 0 ].process[ 0 ].period = FRAME;
    spec.partition[ 0 ].process[ 0 ].time_capacity = 3U;
    spec.partition[ 0 ].action[ MAXRTOS_FAULT_MEMORY_ACCESS ] =
        MAXRTOS_HM_ACTION_HALT_PARTITION;
    sim_build( &spec );

    SIM_REQUIRE( sim_start( 12U * FRAME ) );
    SIM_EXPECT_EQ( s_attempts, 1U );
    sim_shutdown();
}

static sim_case_t const s_cases[] = {
    SIM_CASE(
        test_periodic_release_is_exact,
        "A periodic process is released exactly every period" ),
    SIM_CASE(
        test_completing_within_the_capacity_never_misses,
        "Completing within the time capacity never reports a miss" ),
    SIM_CASE(
        test_an_overrun_is_detected_and_the_process_restarted,
        "An overrun is detected at its deadline; the process is restarted and "
        "re-released" ),
    SIM_CASE(
        test_one_late_release_causes_one_miss,
        "A process late once misses once" ),
    SIM_CASE(
        test_the_deadline_is_wall_clock_not_a_cpu_budget,
        "A starved process misses its deadline having used no CPU" ),
    SIM_CASE(
        test_halt_on_a_miss_stops_only_that_partition,
        "halt_partition on a miss stops only that partition" ),
    SIM_CASE(
        test_a_blocked_process_that_misses_is_restarted_off_the_wait_list,
        "A process blocked on IPC that misses is restarted off the wait list" ),
    SIM_CASE(
        test_the_cpu_idles_while_a_lone_process_waits_for_its_release,
        "The CPU idles while a lone process waits for its release" ),
    SIM_CASE(
        test_a_slot_with_nothing_ready_does_not_run_the_previous_partition,
        "A slot with nothing ready idles instead of running the previous "
        "partition" ),
    SIM_CASE(
        test_a_deadline_miss_has_its_own_policy,
        "A deadline miss follows its own policy, independent of memory "
        "faults" ),
};

int main(
    int argc,
    char ** argv )
{
    int status = sim_run_suite(
        "deadline_supervision",
        s_cases,
        sizeof( s_cases ) / sizeof( s_cases[ 0 ] ),
        argc,
        argv );

    sim_shutdown();

    return status;
}
