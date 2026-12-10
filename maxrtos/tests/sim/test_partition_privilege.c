/**
 * @file test_partition_privilege.c
 * @brief Privilege is a property of the partition, never of a process.
 *
 * Verifies
 * - Application partitions are unprivileged by default: their
 *   processes cannot touch kernel memory.
 * - A system partition runs privileged: its processes can use
 *   kernel memory that application partitions cannot.
 * - All processes of a partition share its privilege.
 * - With the privileged default map disabled (deny by default),
 *   even a privileged process cannot touch memory no region
 *   maps, and the failure is contained like any other fault.
 *
 * The build runs with PRIVDEFENA clear (see sim_system.c), so these also show
 * that the kernel itself needs nothing beyond its explicit regions.
 */

#include "sim_system.h"
#include "sim_test.h"

#include "maxrtos/arch/cortex_m7/context_switch.h"
#include "maxrtos/yield.h"

#define UNMAPPED_ADDRESS ( 0x40000000UL ) /* outside every region */

typedef enum
{
    ACCESS_KERNEL,
    ACCESS_UNMAPPED
} target_t;

static volatile uint32_t s_ok[ 4 ];
static volatile uint32_t s_attempts[ 4 ];
static volatile uint32_t s_progress;

static void poke(
    uint32_t slot,
    target_t target )
{
    uint32_t address =
        ( target == ACCESS_KERNEL ) ? SIM_KERNEL_GUARD : UNMAPPED_ADDRESS;

    s_attempts[ slot ]++;

    if( sim_write32( address, 0x1234U ) )
    {
        s_ok[ slot ]++;
    }

    for( ;; )
    {
        maxrtos_yield();
    }
}

static void kernel_poker_0( void * arg )
{
    ( void ) arg;
    poke( 0U, ACCESS_KERNEL );
}
static void kernel_poker_1( void * arg )
{
    ( void ) arg;
    poke( 1U, ACCESS_KERNEL );
}
static void kernel_poker_2( void * arg )
{
    ( void ) arg;
    poke( 2U, ACCESS_KERNEL );
}
static void unmapped_poker( void * arg )
{
    ( void ) arg;
    poke( 3U, ACCESS_UNMAPPED );
}

static void bystander( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        s_progress++;
        sim_cpu_work( 100U );
        maxrtos_yield();
    }
}

static void reset( void )
{
    unsigned i;

    for( i = 0U; i < 4U; i++ )
    {
        s_ok[ i ] = 0U;
        s_attempts[ i ] = 0U;
    }

    s_progress = 0U;
}

static void test_application_partition_is_unprivileged_by_default( void )
{
    sim_system_spec_t spec;
    uint32_t * guard;

    reset();
    sim_spec_two_partitions( &spec, kernel_poker_0, bystander );
    sim_build( &spec );

    guard = sim_mem_ptr( SIM_KERNEL_GUARD, 4U );
    *guard = 0xC0FFEEUL;

    SIM_EXPECT( !maxrtos_arch_partition_is_privileged( 0U ) );
    SIM_EXPECT( !maxrtos_arch_partition_is_privileged( 1U ) );

    SIM_REQUIRE( sim_start( 120U ) );

    SIM_EXPECT( s_attempts[ 0 ] >= 2U ); /* faulted and was restarted */
    SIM_EXPECT_EQ( s_ok[ 0 ], 0U );
    SIM_EXPECT_EQ( *guard, 0xC0FFEEUL );
    SIM_EXPECT( s_progress > 50U );
    sim_shutdown();
}

static void test_system_partition_runs_privileged( void )
{
    sim_system_spec_t spec;
    uint32_t * guard;

    reset();
    sim_spec_two_partitions( &spec, kernel_poker_0, bystander );
    spec.partition[ 0 ].system = true;
    sim_build( &spec );

    guard = sim_mem_ptr( SIM_KERNEL_GUARD, 4U );
    *guard = 0xC0FFEEUL;

    SIM_EXPECT( maxrtos_arch_partition_is_privileged( 0U ) );
    SIM_EXPECT( !maxrtos_arch_partition_is_privileged( 1U ) );

    SIM_REQUIRE( sim_start( 60U ) );

    SIM_EXPECT_EQ( s_attempts[ 0 ], 1U ); /* no fault, no restart */
    SIM_EXPECT_EQ( s_ok[ 0 ], 1U );
    SIM_EXPECT_EQ( *guard, 0x1234U ); /* the write landed */
    SIM_EXPECT( !sim_halted() );
    sim_shutdown();
}

static void test_every_process_of_a_partition_shares_its_privilege( void )
{
    sim_system_spec_t spec;

    reset();
    sim_spec_two_partitions( &spec, kernel_poker_0, bystander );
    spec.partition[ 0 ].system = true;
    spec.partition[ 0 ].process_count = 2U;
    spec.partition[ 0 ].process[ 1 ].entry = kernel_poker_1;
    spec.partition[ 0 ].process[ 1 ].priority = 5U;

    /* An application partition with two processes: neither may. */
    spec.partition[ 1 ].process_count = 2U;
    spec.partition[ 1 ].process[ 0 ].entry = kernel_poker_2;
    spec.partition[ 1 ].process[ 1 ].entry = bystander;
    spec.partition[ 1 ].process[ 1 ].priority = 5U;
    sim_build( &spec );

    SIM_REQUIRE( sim_start( 160U ) );

    SIM_EXPECT_EQ( s_ok[ 0 ], 1U ); /* both system-partition processes */
    SIM_EXPECT_EQ( s_ok[ 1 ], 1U );
    SIM_EXPECT_EQ( s_ok[ 2 ], 0U ); /* application partition process */
    SIM_EXPECT( s_attempts[ 2 ] >= 2U );
    sim_shutdown();
}

static void test_privileged_process_cannot_touch_unmapped_memory( void )
{
    sim_system_spec_t spec;

    reset();
    sim_spec_two_partitions( &spec, unmapped_poker, bystander );
    spec.partition[ 0 ].system = true;
    sim_build( &spec );

    SIM_REQUIRE( sim_start( 120U ) );

    /* No region maps the address, the default map is off: the privileged
     * access faults, and is restarted like any other. */
    SIM_EXPECT( s_attempts[ 3 ] >= 2U );
    SIM_EXPECT_EQ( s_ok[ 3 ], 0U );
    SIM_EXPECT( s_progress > 50U );
    SIM_EXPECT( !sim_halted() );
    sim_shutdown();
}

static sim_case_t const s_cases[] = {
    SIM_CASE(
        test_application_partition_is_unprivileged_by_default,
        "An application partition cannot touch kernel memory" ),
    SIM_CASE(
        test_system_partition_runs_privileged,
        "A system partition can use kernel memory" ),
    SIM_CASE(
        test_every_process_of_a_partition_shares_its_privilege,
        "Privilege is per partition: all its processes share it" ),
    SIM_CASE(
        test_privileged_process_cannot_touch_unmapped_memory,
        "Deny by default: privileged code faults on unmapped memory" ),
};

int main(
    int argc,
    char ** argv )
{
    int status = sim_run_suite(
        "partition_privilege",
        s_cases,
        sizeof( s_cases ) / sizeof( s_cases[ 0 ] ),
        argc,
        argv );

    sim_shutdown();

    return status;
}
