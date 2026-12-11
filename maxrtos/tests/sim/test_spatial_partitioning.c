/**
 * @file test_spatial_partitioning.c
 * @brief Memory isolation between partitions, enforced by the MPU.
 */

#include "sim_system.h"
#include "sim_test.h"
#include "sim_mpu_regs.h"

#include "maxrtos/arch/cortex_m7/mpu_hw.h"
#include "maxrtos/timing.h"

#define CANARY       ( 0xC0FFEE42UL )
#define PROBE_OFFSET ( 64U ) /* inside a stack's unused low end */

static volatile uint32_t s_attempts;
static volatile uint32_t s_returned_from_denied_access;
static volatile uint32_t s_ok_write;
static volatile uint32_t s_ok_readback;
static volatile uint32_t s_ok_read;
static volatile uint32_t s_peer_progress;
static volatile uint32_t s_done;

static void watcher( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        s_peer_progress++;
        sim_cpu_work( 100U );
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void build_two( void ( *p0_main )( void * ) )
{
    sim_system_spec_t spec;

    sim_spec_two_partitions( &spec, p0_main, watcher );
    spec.partition[ 0 ].process_count = 2U;
    spec.partition[ 0 ].process[ 1 ].entry = watcher;
    spec.partition[ 0 ].process[ 1 ].priority = 5U;

    spec.port_count = 2U;
    spec.port[ 0 ].message_size = 4U;
    spec.port[ 0 ].capacity = 4U;
    spec.port[ 0 ].sender_mask = 0x1U; /* partition 0 only */
    spec.port[ 0 ].receiver_mask = 0x1U;
    spec.port[ 1 ].message_size = 4U;
    spec.port[ 1 ].capacity = 4U;
    spec.port[ 1 ].sender_mask = 0x2U; /* partition 1 only */
    spec.port[ 1 ].receiver_mask = 0x2U;

    sim_build( &spec );
}

static void reset( void )
{
    s_attempts = 0U;
    s_returned_from_denied_access = 0U;
    s_ok_write = 0U;
    s_ok_readback = 0U;
    s_ok_read = 0U;
    s_peer_progress = 0U;
    s_done = 0U;
}

static uint32_t domain_probe(
    uint32_t partition,
    uint32_t stack_index )
{
    return sim_system()->domain_base[ partition ] +
           ( stack_index * SIM_STACK_BYTES ) + PROBE_OFFSET;
}

static void own_memory_user( void * arg )
{
    uint32_t value = 0U;

    ( void ) arg;

    s_ok_write = sim_write32( domain_probe( 0U, 0U ), 0x11112222UL ) ? 1U : 0U;
    s_ok_readback = ( sim_read32( domain_probe( 0U, 0U ), &value ) &&
                      ( value == 0x11112222UL ) )
                        ? 1U
                        : 0U;

    /* The peer process's stack lives in the same domain. */
    s_ok_read = sim_write32( domain_probe( 0U, 1U ), 0x33334444UL ) ? 1U : 0U;
    s_done = 1U;

    for( ;; )
    {
        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void test_process_can_use_its_own_partitions_memory( void )
{
    reset();
    build_two( own_memory_user );
    SIM_REQUIRE( sim_start( 30U ) );

    SIM_REQUIRE_EQ( s_done, 1U );
    SIM_EXPECT_EQ( s_ok_write, 1U );
    SIM_EXPECT_EQ( s_ok_readback, 1U );
    SIM_EXPECT( !sim_halted() );
    SIM_EXPECT_EQ( sim_model_violations(), 0U );
    sim_shutdown();
}

static void test_peer_processes_share_their_partitions_memory( void )
{
    uint32_t * peer_word;

    reset();
    build_two( own_memory_user );
    SIM_REQUIRE( sim_start( 30U ) );

    /* Isolation is per partition, not per process. */
    SIM_REQUIRE_EQ( s_done, 1U );
    SIM_EXPECT_EQ( s_ok_read, 1U );
    peer_word = sim_mem_ptr( domain_probe( 0U, 1U ), 4U );
    SIM_REQUIRE( peer_word != NULL );
    SIM_EXPECT_EQ( *peer_word, 0x33334444UL );
    sim_shutdown();
}

static volatile uint32_t s_target_address;
static volatile uint32_t s_do_write;

static void trespasser( void * arg )
{
    uint32_t value = 0U;

    ( void ) arg;
    s_attempts++;

    if( s_do_write != 0U )
    {
        ( void ) sim_write32( s_target_address, 0xBADBADUL );
    }
    else
    {
        ( void ) sim_read32( s_target_address, &value );
    }

    /* Not reached if the access faults. */
    s_returned_from_denied_access++;

    for( ;; )
    {
        ( void ) maxrtos_timed_wait( 0 );
    }
}

/* Returns the canary word, or NULL if unmapped. */
static uint32_t * run_trespass(
    uint32_t address,
    uint32_t is_write )
{
    uint32_t * word;

    reset();
    build_two( trespasser );
    s_target_address = address;
    s_do_write = is_write;

    word = sim_mem_ptr( address, 4U );

    if( word != NULL )
    {
        *word = ( uint32_t ) CANARY;
    }

    SIM_REQUIRE( sim_start( 120U ) );

    return word;
}

static void expect_denied( uint32_t * word )
{
    /* It faulted, was restarted and tried again. */
    SIM_EXPECT( s_attempts >= 2U );
    SIM_EXPECT_EQ( s_returned_from_denied_access, 0U );

    if( word != NULL )
    {
        SIM_EXPECT_EQ( *word, CANARY );
    }

    SIM_EXPECT( s_peer_progress > 100U );
    SIM_EXPECT( !sim_halted() );
}

static void test_foreign_partition_memory_is_inaccessible( void )
{
    uint32_t * word;

    word = run_trespass( domain_probe( 1U, 0U ), 1U );
    expect_denied( word );
    sim_shutdown();

    word = run_trespass( domain_probe( 1U, 0U ), 0U );
    expect_denied( word );
    sim_shutdown();
}

static void test_kernel_memory_is_inaccessible( void )
{
    uint32_t * word;

    word = run_trespass( SIM_KERNEL_GUARD, 1U );
    expect_denied( word );
    sim_shutdown();

    word = run_trespass( SIM_KERNEL_GUARD, 0U );
    expect_denied( word );
    sim_shutdown();
}

static void test_flash_is_read_only_for_partitions( void )
{
    uint32_t * word;

    /* Map a page, so the write fails on permission only. */
    reset();
    build_two( trespasser );
    ( void ) sim_mem_map( "FLASH", 0x08000000UL, 0x1000U );
    s_target_address = 0x08000010UL;
    s_do_write = 1U;
    word = sim_mem_ptr( 0x08000010UL, 4U );
    *word = ( uint32_t ) CANARY;
    SIM_REQUIRE( sim_start( 120U ) );
    expect_denied( word );
    sim_shutdown();
}

static void idle_process( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        sim_cpu_work( 100U );
    }
}

static void test_mpu_maps_exactly_the_running_partition( void )
{
    sim_system_spec_t spec;
    sim_system_t * sys;
    uint32_t i;

    /* The module has ports, and they must not show up in the MPU. */
    sim_spec_two_partitions( &spec, idle_process, idle_process );
    spec.port_count = 3U;
    spec.port[ 0 ].message_size = 4U;
    spec.port[ 0 ].capacity = 2U;
    spec.port[ 0 ].sender_mask = 0x1U;
    spec.port[ 0 ].receiver_mask = 0x2U;
    spec.port[ 1 ].message_size = 4U;
    spec.port[ 1 ].capacity = 2U;
    spec.port[ 1 ].sender_mask = 0x2U;
    spec.port[ 1 ].receiver_mask = 0x1U;
    spec.port[ 2 ].message_size = 4U;
    spec.port[ 2 ].capacity = 2U;
    spec.port[ 2 ].sender_mask = 0x3U;
    spec.port[ 2 ].receiver_mask = 0x3U;
    sim_build( &spec );
    sys = sim_system();

    SIM_REQUIRE( sim_start( 1U ) );

    for( i = 1U; i < 64U; i++ )
    {
        uint32_t base;
        uint32_t size;
        uint32_t access;
        int32_t running = sim_partition_at_tick( sim_tick() );
        uint32_t p;
        uint32_t region;

        SIM_REQUIRE( ( running == 0 ) || ( running == 1 ) );
        p = ( uint32_t ) running;

        SIM_REQUIRE( sim_mpu_region_info( 8U, &base, &size, &access ) );
        SIM_REQUIRE_EQ( base, sys->domain_base[ p ] );
        SIM_REQUIRE_EQ( size, sys->domain_size[ p ] );
        SIM_REQUIRE_EQ( access, 3U ); /* read/write for user and privileged */

        /* No region maps a port. */
        for( region = 9U; region < 16U; region++ )
        {
            SIM_REQUIRE(
                !sim_mpu_region_info( region, &base, &size, &access ) );
        }

        SIM_REQUIRE( sim_run( 1U ) );
    }

    SIM_EXPECT_EQ( sim_model_violations(), 0U );
    sim_shutdown();
}

static uint32_t attributes_at( uint32_t base )
{
    sim_mpu_reset();
    SIM_EXPECT_EQ(
        maxrtos_arch_mpu_configure_region(
            0U, base, 0x10000U, MAXRTOS_MPU_ACCESS_READ_WRITE, false ),
        MAXRTOS_OK );

    return sim_mpu_region_attributes( 0U );
}

static void test_peripheral_regions_are_device_memory( void )
{
    /* TEX, S, C, B */
    uint32_t const normal = 0x03U;
    uint32_t const device = 0x01U;

    SIM_EXPECT_EQ( attributes_at( 0x08000000UL ), normal ); /* flash */
    SIM_EXPECT_EQ( attributes_at( 0x24000000UL ), normal ); /* RAM */
    SIM_EXPECT_EQ( attributes_at( 0x40000000UL ), device );
    SIM_EXPECT_EQ( attributes_at( 0x58000000UL ), device );
    SIM_EXPECT_EQ( attributes_at( 0x60000000UL ), normal ); /* external RAM */
    SIM_EXPECT_EQ( attributes_at( 0xA0000000UL ), device );
}

static void test_regions_left_by_earlier_code_are_disabled( void )
{
    /* Enabled, 128K, full access. */
    uint32_t const rasr = ( 3UL << 24U ) | ( 16UL << 1U ) | 1UL;
    uint32_t const leftover[] = { 6U, 7U, 8U, 12U };
    uint32_t base;
    uint32_t size;
    uint32_t access;
    unsigned i;

    build_two( watcher );

    for( i = 0U; i < 4U; i++ )
    {
        sim_mpu_write( SIM_MPU_REG_RNR, leftover[ i ] );
        sim_mpu_write( SIM_MPU_REG_RBAR, SIM_DTCM_BASE );
        sim_mpu_write( SIM_MPU_REG_RASR, rasr );
    }

    maxrtos_arch_mpu_init( false );

    for( i = 0U; i < 4U; i++ )
    {
        SIM_EXPECT(
            !sim_mpu_region_info( leftover[ i ], &base, &size, &access ) );
    }

    /* The configured ones stay. */
    for( i = 0U; i < 4U; i++ )
    {
        SIM_EXPECT( sim_mpu_region_info( i, &base, &size, &access ) );
    }

    sim_shutdown();
}

static sim_case_t const s_cases[] = {
    SIM_CASE(
        test_process_can_use_its_own_partitions_memory,
        "A process reads and writes its own partition's memory" ),
    SIM_CASE(
        test_foreign_partition_memory_is_inaccessible,
        "Read and write of another partition's memory fault; memory "
        "unchanged" ),
    SIM_CASE(
        test_kernel_memory_is_inaccessible,
        "Read and write of kernel memory fault; memory unchanged" ),
    SIM_CASE(
        test_mpu_maps_exactly_the_running_partition,
        "The MPU maps exactly the running partition on every switch, and no "
        "port" ),
    SIM_CASE(
        test_peer_processes_share_their_partitions_memory,
        "Peer processes share their partition's memory domain" ),
    SIM_CASE(
        test_flash_is_read_only_for_partitions,
        "Flash is read-only for every partition" ),
    SIM_CASE(
        test_peripheral_regions_are_device_memory,
        "Peripheral regions are Device memory, not cacheable" ),
    SIM_CASE(
        test_regions_left_by_earlier_code_are_disabled,
        "MPU regions left enabled by earlier code are disabled" ),
};

int main(
    int argc,
    char ** argv )
{
    int status = sim_run_suite(
        "spatial_partitioning",
        s_cases,
        sizeof( s_cases ) / sizeof( s_cases[ 0 ] ),
        argc,
        argv );

    sim_shutdown();

    return status;
}
