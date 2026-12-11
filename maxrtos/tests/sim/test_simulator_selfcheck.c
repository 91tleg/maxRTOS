/**
 * @file test_simulator_selfcheck.c
 * @brief Checks the simulator itself: MPU model, memory, clock and
 *        context hand-over.
 */

#include <string.h>

#include "sim_system.h"
#include "sim_test.h"

#include "maxrtos/arch/cortex_m7/mpu_hw.h"
#include "maxrtos/scheduler.h"
#include "maxrtos/timing.h"

static void program(
    uint32_t region,
    uint32_t base,
    uint32_t size,
    maxrtos_mpu_access_t access )
{
    SIM_REQUIRE_EQ(
        maxrtos_arch_mpu_configure_region( region, base, size, access, false ),
        MAXRTOS_OK );
}

static void mpu_fresh( void )
{
    sim_reset();
    maxrtos_arch_mpu_init( true );
}

static void test_mpu_ap_encodings( void )
{
    mpu_fresh();

    program( 0U, 0x20000000UL, 0x1000UL, MAXRTOS_MPU_ACCESS_READ_WRITE );
    program( 1U, 0x20010000UL, 0x1000UL, MAXRTOS_MPU_ACCESS_READ_ONLY );
    program( 2U, 0x20020000UL, 0x1000UL, MAXRTOS_MPU_ACCESS_PRIV_READ_WRITE );
    program( 3U, 0x20030000UL, 0x1000UL, MAXRTOS_MPU_ACCESS_PRIV_READ_ONLY );
    program( 4U, 0x20040000UL, 0x1000UL, MAXRTOS_MPU_ACCESS_NONE );

    /* full access */
    SIM_EXPECT( sim_mpu_access_ok( 0x20000000UL, 4U, true, false ) );
    SIM_EXPECT( sim_mpu_access_ok( 0x20000000UL, 4U, false, false ) );

    /* read-only for everyone */
    SIM_EXPECT( sim_mpu_access_ok( 0x20010000UL, 4U, false, false ) );
    SIM_EXPECT( !sim_mpu_access_ok( 0x20010000UL, 4U, true, false ) );
    SIM_EXPECT( !sim_mpu_access_ok( 0x20010000UL, 4U, true, true ) );

    /* privileged read/write, no user access */
    SIM_EXPECT( sim_mpu_access_ok( 0x20020000UL, 4U, true, true ) );
    SIM_EXPECT( !sim_mpu_access_ok( 0x20020000UL, 4U, false, false ) );
    SIM_EXPECT( !sim_mpu_access_ok( 0x20020000UL, 4U, true, false ) );

    /* privileged read-only */
    SIM_EXPECT( sim_mpu_access_ok( 0x20030000UL, 4U, false, true ) );
    SIM_EXPECT( !sim_mpu_access_ok( 0x20030000UL, 4U, true, true ) );
    SIM_EXPECT( !sim_mpu_access_ok( 0x20030000UL, 4U, false, false ) );

    /* no access at all */
    SIM_EXPECT( !sim_mpu_access_ok( 0x20040000UL, 4U, false, true ) );
    SIM_EXPECT( !sim_mpu_access_ok( 0x20040000UL, 4U, false, false ) );

    SIM_EXPECT_EQ( sim_model_violations(), 0U );
}

static void test_mpu_boundaries_and_straddling( void )
{
    mpu_fresh();
    program( 0U, 0x20000000UL, 0x1000UL, MAXRTOS_MPU_ACCESS_READ_WRITE );

    SIM_EXPECT(
        sim_mpu_access_ok( 0x20000FFCUL, 4U, true, false ) ); /* last word */
    SIM_EXPECT( !sim_mpu_access_ok(
        0x20001000UL, 4U, true, false ) ); /* first word after */
    SIM_EXPECT( !sim_mpu_access_ok(
        0x20000FFEUL, 4U, true, false ) ); /* straddles the end */
    SIM_EXPECT( !sim_mpu_access_ok(
        0x1FFFFFFCUL, 8U, true, false ) ); /* straddles the start */
    SIM_EXPECT( !sim_mpu_access_ok(
        0xFFFFFFF0UL, 0x40U, false, true ) ); /* wraps the address space */
    SIM_EXPECT(
        sim_mpu_access_ok( 0x20000800UL, 0U, true, false ) ); /* empty range */
}

static void test_mpu_default_map_and_privdefena( void )
{
    mpu_fresh(); /* maxrtos_arch_mpu_init() sets ENABLE | PRIVDEFENA */

    SIM_EXPECT( sim_mpu_enabled() );

    /* Unmapped: only privileged code gets in, through the default map. */
    SIM_EXPECT( sim_mpu_access_ok( 0x40000000UL, 4U, true, true ) );
    SIM_EXPECT( !sim_mpu_access_ok( 0x40000000UL, 4U, false, false ) );
}

static void test_mpu_privdefena_clear_denies_unmapped_access_to_everyone( void )
{
    sim_reset();
    maxrtos_arch_mpu_init( false );

    SIM_EXPECT( sim_mpu_enabled() );
    SIM_EXPECT( !sim_mpu_access_ok(
        0x40000000UL, 4U, false, true ) ); /* privileged too */
    SIM_EXPECT( !sim_mpu_access_ok( 0x40000000UL, 4U, false, false ) );

    program( 2U, 0x20000000UL, 0x1000UL, MAXRTOS_MPU_ACCESS_PRIV_READ_WRITE );
    SIM_EXPECT( sim_mpu_access_ok( 0x20000000UL, 4U, true, true ) );
    SIM_EXPECT( !sim_mpu_access_ok( 0x20000000UL, 4U, true, false ) );
}

static void test_mpu_highest_numbered_region_wins( void )
{
    mpu_fresh();

    /* A read-write region inside a larger read-only one. */
    program( 0U, 0x20000000UL, 0x10000UL, MAXRTOS_MPU_ACCESS_READ_ONLY );
    program( 5U, 0x20004000UL, 0x1000UL, MAXRTOS_MPU_ACCESS_READ_WRITE );

    SIM_EXPECT( !sim_mpu_access_ok( 0x20000000UL, 4U, true, false ) );
    SIM_EXPECT( sim_mpu_access_ok( 0x20004000UL, 4U, true, false ) );
    SIM_EXPECT( !sim_mpu_access_ok( 0x20005000UL, 4U, true, false ) );

    /* Judged per byte. */
    SIM_EXPECT( !sim_mpu_access_ok( 0x20003FFCUL, 8U, true, false ) );
    SIM_EXPECT( sim_mpu_access_ok( 0x20003FFCUL, 8U, false, false ) );

    /* A lower number cannot override a higher one. */
    program( 1U, 0x20004000UL, 0x1000UL, MAXRTOS_MPU_ACCESS_NONE );
    SIM_EXPECT( sim_mpu_access_ok( 0x20004000UL, 4U, true, false ) );
}

static void test_mpu_disabled_region_is_ignored( void )
{
    mpu_fresh();
    program( 0U, 0x20000000UL, 0x1000UL, MAXRTOS_MPU_ACCESS_READ_WRITE );
    SIM_EXPECT( sim_mpu_access_ok( 0x20000000UL, 4U, true, false ) );

    /* The driver disables a region with RASR = 0. */
    maxrtos_arch_mpu_init( true );
    sim_mpu_write( 1U, 0U );
    sim_mpu_write( 3U, 0U );
    SIM_EXPECT( !sim_mpu_access_ok( 0x20000000UL, 4U, true, false ) );
}

static void test_mpu_misaligned_region_is_a_model_violation( void )
{
    mpu_fresh();

    /* Base not aligned to the size, so the model rejects it. */
    sim_mpu_write( 1U, 3U );
    sim_mpu_write( 2U, 0x20000400UL );
    sim_mpu_write( 3U, ( 11U << 1U ) | 1U ); /* SIZE = 11 -> 4 KiB, enabled */

    SIM_EXPECT_EQ( sim_model_violations(), 1U );
    SIM_EXPECT( !sim_mpu_access_ok( 0x20000400UL, 4U, false, false ) );
}

static void test_memory_map_translation( void )
{
    uint8_t * a;
    uint8_t * b;

    sim_reset();
    a = sim_mem_map( "A", 0x20000000UL, 0x1000U );
    b = sim_mem_map( "B", 0x24000000UL, 0x2000U );
    SIM_REQUIRE( ( a != NULL ) && ( b != NULL ) );

    SIM_EXPECT( sim_mem_ptr( 0x20000000UL, 4U ) == a );
    SIM_EXPECT( sim_mem_ptr( 0x24000010UL, 4U ) == b + 0x10 );
    SIM_EXPECT( sim_mem_ptr( 0x20000FFDUL, 4U ) == NULL ); /* crosses the end */
    SIM_EXPECT( sim_mem_ptr( 0x30000000UL, 1U ) == NULL ); /* unmapped */

    SIM_EXPECT_EQ( sim_ptr_to_uaddr( a + 0x20 ), 0x20000020UL );
    SIM_EXPECT_EQ( sim_ptr_to_uaddr( b + 0x1FFF ), 0x24001FFFUL );
    SIM_EXPECT_EQ( sim_ptr_to_uaddr( &a ), 0U ); /* host stack: unmapped */
}

static volatile uint32_t s_entry_count[ 2 ];

static void counting_entry_a( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        s_entry_count[ 0 ]++;
        sim_cpu_work( 100U );
    }
}

static void counting_entry_b( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        s_entry_count[ 1 ]++;
        sim_cpu_work( 100U );
    }
}

static void test_virtual_clock_is_exact_and_deterministic( void )
{
    sim_system_spec_t spec;
    uint32_t first_run[ 2 ];
    unsigned run;

    for( run = 0U; run < 2U; run++ )
    {
        s_entry_count[ 0 ] = 0U;
        s_entry_count[ 1 ] = 0U;

        sim_spec_two_partitions( &spec, counting_entry_a, counting_entry_b );
        sim_build( &spec );
        SIM_REQUIRE( sim_start( 80U ) );

        SIM_EXPECT_EQ( sim_tick(), 80U );

        /* 10 iterations per tick, give or take one. */
        if( run == 0U )
        {
            first_run[ 0 ] = s_entry_count[ 0 ];
            first_run[ 1 ] = s_entry_count[ 1 ];
            SIM_EXPECT( s_entry_count[ 0 ] > 0U );
            SIM_EXPECT( s_entry_count[ 1 ] > 0U );
        }
        else
        {
            /* Deterministic. */
            SIM_EXPECT_EQ( s_entry_count[ 0 ], first_run[ 0 ] );
            SIM_EXPECT_EQ( s_entry_count[ 1 ], first_run[ 1 ] );
        }
    }

    SIM_EXPECT_EQ( sim_model_violations(), 0U );
    sim_shutdown();
}

static void test_run_can_be_resumed_in_slices( void )
{
    sim_system_spec_t spec;
    uint32_t whole;

    s_entry_count[ 0 ] = 0U;
    s_entry_count[ 1 ] = 0U;
    sim_spec_two_partitions( &spec, counting_entry_a, counting_entry_b );
    sim_build( &spec );
    SIM_REQUIRE( sim_start( 64U ) );
    whole = s_entry_count[ 0 ] + s_entry_count[ 1 ];
    sim_shutdown();

    s_entry_count[ 0 ] = 0U;
    s_entry_count[ 1 ] = 0U;
    sim_build( &spec );
    SIM_REQUIRE( sim_start( 10U ) );
    SIM_REQUIRE( sim_run( 14U ) );
    SIM_REQUIRE( sim_run( 40U ) );
    SIM_EXPECT_EQ( sim_tick(), 64U );

    /* Splitting a run changes nothing. */
    SIM_EXPECT_EQ( s_entry_count[ 0 ] + s_entry_count[ 1 ], whole );
    sim_shutdown();
}

static void test_scheduler_start_without_processes_halts( void )
{
    sim_system_spec_t spec;

    sim_spec_two_partitions( &spec, counting_entry_a, counting_entry_b );
    spec.partition[ 0 ].process_count = 0U;
    spec.partition[ 1 ].process_count = 0U;
    sim_build( &spec );

    SIM_EXPECT( !sim_start( 5U ) );
    SIM_EXPECT( sim_halted() );
    SIM_EXPECT( sim_halt_reason() != NULL );
    sim_shutdown();
}

static sim_case_t const s_cases[] = {
    SIM_CASE(
        test_mpu_ap_encodings,
        "MPU AP encodings decide access as PMSAv7 specifies" ),
    SIM_CASE(
        test_mpu_boundaries_and_straddling,
        "MPU region boundaries, straddling and wrap-around" ),
    SIM_CASE(
        test_mpu_default_map_and_privdefena,
        "PRIVDEFENA gives privileged code the default map only" ),
    SIM_CASE(
        test_mpu_privdefena_clear_denies_unmapped_access_to_everyone,
        "PRIVDEFENA clear: unmapped access is denied even to privileged code" ),
    SIM_CASE(
        test_mpu_highest_numbered_region_wins,
        "Overlapping regions: the highest number wins" ),
    SIM_CASE(
        test_mpu_disabled_region_is_ignored, "A disabled region maps nothing" ),
    SIM_CASE(
        test_mpu_misaligned_region_is_a_model_violation,
        "An illegally programmed region is reported" ),
    SIM_CASE( test_memory_map_translation, "Virtual/host address translation" ),
    SIM_CASE(
        test_virtual_clock_is_exact_and_deterministic,
        "Virtual time is exact and runs are bit-identical" ),
    SIM_CASE(
        test_run_can_be_resumed_in_slices,
        "Slicing a run does not change its outcome" ),
    SIM_CASE(
        test_scheduler_start_without_processes_halts,
        "Start-up with nothing to run halts and is reported" ),
};

int main(
    int argc,
    char ** argv )
{
    int status = sim_run_suite(
        "simulator_selfcheck",
        s_cases,
        sizeof( s_cases ) / sizeof( s_cases[ 0 ] ),
        argc,
        argv );

    sim_shutdown();

    return status;
}
