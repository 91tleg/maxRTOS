/**
 * @file sim_system.c
 * @brief Builds a partitioned RTOS system on the virtual target.
 */

#include <string.h>

#include "sim_system.h"
#include "sim_test.h"

#include "maxrtos/arch/cortex_m7/fault_handlers.h"
#include "maxrtos/arch/cortex_m7/mpu_hw.h"
#include "maxrtos/arch/cortex_m7/systick.h"
#include "maxrtos/arch/cortex_m7/context_switch.h"
#include "maxrtos/kernel/process.h"
#include "maxrtos/kernel/tick.h"
#include "maxrtos/kernel/timing.h"

#define PORT_STORAGE_BYTES ( 1024U )

static uint8_t s_port_storage[ SIM_MAX_PORTS ][ PORT_STORAGE_BYTES ];
static uint8_t s_sampling_storage[ SIM_MAX_PORTS ][ PORT_STORAGE_BYTES ];

static sim_system_t s_system;

sim_system_t * sim_system( void )
{
    return &s_system;
}

static uint32_t round_up_pow2( uint32_t value )
{
    uint32_t p = 1U;

    while( p < value )
    {
        p <<= 1U;
    }

    return p;
}

void sim_spec_defaults( sim_system_spec_t * spec )
{
    uint32_t p;
    uint32_t f;

    ( void ) memset( spec, 0, sizeof( *spec ) );

    for( p = 0U; p < SIM_MAX_PARTITIONS; p++ )
    {
        for( f = 0U; f < ( uint32_t ) MAXRTOS_FAULT_COUNT; f++ )
        {
            spec->partition[ p ].action[ f ] = MAXRTOS_HM_ACTION_COUNT;
        }
    }
}

void sim_spec_two_partitions(
    sim_system_spec_t * spec,
    void ( *p0_entry )( void * ),
    void ( *p1_entry )( void * ) )
{
    sim_spec_defaults( spec );

    spec->partition_count = 2U;
    spec->partition[ 0 ].process_count = 1U;
    spec->partition[ 0 ].process[ 0 ].entry = p0_entry;
    spec->partition[ 0 ].process[ 0 ].priority = 5U;
    spec->partition[ 1 ].process_count = 1U;
    spec->partition[ 1 ].process[ 0 ].entry = p1_entry;
    spec->partition[ 1 ].process[ 0 ].priority = 5U;

    spec->slot_count = 2U;
    spec->slot[ 0 ].partition_id = 0U;
    spec->slot[ 0 ].duration_ticks = 5U;
    spec->slot[ 1 ].partition_id = 1U;
    spec->slot[ 1 ].duration_ticks = 3U;
}

void sim_build( sim_system_spec_t const * spec )
{
    sim_system_t * sys = &s_system;
    uint32_t sram_cursor;
    uint32_t p;
    uint32_t i;
    uint8_t * sram;

    SIM_REQUIRE( spec->partition_count > 0U );
    SIM_REQUIRE( spec->partition_count <= SIM_SRAM_SIZE / ( 128U * 1024U ) );

    sim_reset();
    ( void ) memset( sys, 0, sizeof( *sys ) );

    ( void ) sim_mem_map( "DTCM", SIM_DTCM_BASE, SIM_DTCM_SIZE );
    sram = sim_mem_map( "SRAM", SIM_SRAM_BASE, SIM_SRAM_SIZE );
    SIM_REQUIRE( sram != NULL );

    /* Partition table and the health monitor (generated config order). */
    SIM_REQUIRE_EQ( maxrtos_partition_table_init( &sys->table ), MAXRTOS_OK );
    maxrtos_arch_set_partition_table( &sys->table );

    SIM_REQUIRE_EQ( maxrtos_hm_init( &sys->hm ), MAXRTOS_OK );

    for( p = 0U; p < spec->partition_count; p++ )
    {
        uint32_t f;

        for( f = 0U; f < ( uint32_t ) MAXRTOS_FAULT_COUNT; f++ )
        {
            maxrtos_hm_action_t action = spec->partition[ p ].action[ f ];

            if( action == MAXRTOS_HM_ACTION_COUNT )
            {
                action = MAXRTOS_HM_ACTION_RESTART_PROCESS;
            }

            SIM_REQUIRE_EQ(
                maxrtos_hm_set_policy(
                    &sys->hm,
                    ( maxrtos_partition_id_t ) p,
                    ( maxrtos_fault_type_t ) f,
                    action ),
                MAXRTOS_OK );
        }
    }

    maxrtos_arch_set_health_monitor( &sys->hm );
    maxrtos_arch_fault_handlers_init();

    /* Privilege is production state that outlives one build: start from
     * "everything unprivileged", then apply the spec, as a reset does. */
    for( p = 0U; p < MAXRTOS_MAX_PARTITIONS; p++ )
    {
        maxrtos_arch_set_partition_privileged(
            ( maxrtos_partition_id_t ) p, false );
    }

    for( p = 0U; p < spec->partition_count; p++ )
    {
        if( spec->partition[ p ].system )
        {
            maxrtos_arch_set_partition_privileged(
                ( maxrtos_partition_id_t ) p, true );
        }
    }

    /* One power-of-two, size-aligned MPU domain per partition. */
    SIM_REQUIRE_EQ( maxrtos_mpu_config_init( &sys->mpu ), MAXRTOS_OK );
    sram_cursor = 0U;

    for( p = 0U; p < spec->partition_count; p++ )
    {
        uint32_t stacks = ( spec->partition[ p ].process_count > 0U )
                              ? spec->partition[ p ].process_count
                              : 1U;
        uint32_t size = round_up_pow2( stacks * SIM_STACK_BYTES );

        sram_cursor = ( sram_cursor + size - 1U ) / size * size;
        sys->domain_base[ p ] = SIM_SRAM_BASE + sram_cursor;
        sys->domain_size[ p ] = size;
        sram_cursor += size;

        SIM_REQUIRE_EQ(
            maxrtos_mpu_set_partition_region(
                &sys->mpu,
                ( maxrtos_partition_id_t ) p,
                sys->domain_base[ p ],
                size,
                MAXRTOS_MPU_ACCESS_READ_WRITE,
                false ),
            MAXRTOS_OK );
    }

    maxrtos_arch_mpu_set_config( &sys->mpu );

    /* Static regions, as in the demo's module.json. */
    ( void ) maxrtos_arch_mpu_configure_region(
        0U, 0x08000000UL, 0x200000UL, MAXRTOS_MPU_ACCESS_READ_ONLY, true );
    ( void ) maxrtos_arch_mpu_configure_region(
        1U, 0x58000000UL, 0x80000UL, MAXRTOS_MPU_ACCESS_READ_WRITE, false );
    ( void ) maxrtos_arch_mpu_configure_region(
        2U,
        SIM_DTCM_BASE,
        SIM_DTCM_SIZE,
        MAXRTOS_MPU_ACCESS_PRIV_READ_WRITE,
        false );
    ( void ) maxrtos_arch_mpu_configure_region(
        3U,
        SIM_SRAM_BASE,
        SIM_SRAM_SIZE,
        MAXRTOS_MPU_ACCESS_PRIV_READ_WRITE,
        false );

    /* IPC ports: kernel objects, created by ID as the generated
     * configuration does. Their storage is kernel memory, not simulated
     * memory, so no partition can map it. */
    maxrtos_queue_port_pool_init();

    for( i = 0U; i < spec->port_count; i++ )
    {
        SIM_REQUIRE_EQ(
            maxrtos_queue_port_create(
                s_port_storage[ i ],
                sizeof( s_port_storage[ i ] ),
                spec->port[ i ].message_size,
                spec->port[ i ].capacity,
                spec->port[ i ].sender_mask,
                spec->port[ i ].receiver_mask,
                &sys->port_id[ i ] ),
            MAXRTOS_OK );
    }

    maxrtos_sampling_port_pool_init();

    for( i = 0U; i < spec->sampling_count; i++ )
    {
        SIM_REQUIRE_EQ(
            maxrtos_sampling_port_create(
                s_sampling_storage[ i ],
                sizeof( s_sampling_storage[ i ] ),
                spec->sampling[ i ].message_size,
                spec->sampling[ i ].writer_mask,
                spec->sampling[ i ].reader_mask,
                &sys->sampling_id[ i ] ),
            MAXRTOS_OK );
    }

    maxrtos_arch_mpu_init( false );

    /* Frame schedule, context switching, SysTick wiring. */
    for( i = 0U; i < spec->slot_count; i++ )
    {
        sys->slots[ i ] = spec->slot[ i ];
    }

    maxrtos_kernel_tick_period_set( SIM_TICK_NS );

    SIM_REQUIRE_EQ(
        maxrtos_frame_init( &sys->frame, sys->slots, spec->slot_count ),
        MAXRTOS_OK );
    maxrtos_arch_context_switch_init();
    maxrtos_arch_systick_init( &sys->frame, &sys->table );

    /* Application: create the processes, each on its own stack inside its
     * partition's domain. */
    for( p = 0U; p < spec->partition_count; p++ )
    {
        for( i = 0U; i < spec->partition[ p ].process_count; i++ )
        {
            sim_process_spec_t const * proc =
                &spec->partition[ p ].process[ i ];
            uint8_t * stack = sram + ( sys->domain_base[ p ] - SIM_SRAM_BASE ) +
                              ( i * SIM_STACK_BYTES );

            SIM_REQUIRE_EQ(
                maxrtos_process_create(
                    stack,
                    SIM_STACK_BYTES,
                    ( maxrtos_partition_id_t ) p,
                    proc->priority,
                    proc->entry,
                    proc->arg,
                    &sys->process_id[ p ][ i ] ),
                MAXRTOS_OK );

            if( ( proc->period != 0U ) || ( proc->time_capacity != 0U ) )
            {
                SIM_REQUIRE_EQ(
                    maxrtos_process_set_timing(
                        sys->process_id[ p ][ i ],
                        SIM_TICKS( proc->period ),
                        SIM_TICKS( proc->time_capacity ) ),
                    MAXRTOS_OK );
            }
        }
    }
}
