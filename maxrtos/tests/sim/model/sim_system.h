/**
 * @file sim_system.h
 * @brief Builds a complete partitioned RTOS system on the virtual target.
 *
 * Performs the same steps, in the same order and through the same production
 * APIs, as the generated maxrtos_config_init() plus the application's process
 * creation: partition table, health monitor, per-partition MPU regions,
 * static MPU regions, IPC ports, frame schedule, SysTick wiring. Only the
 * memory layout is decided here instead of by a linker script.
 */

#ifndef MAXRTOS_SIM_SYSTEM_H
#define MAXRTOS_SIM_SYSTEM_H

#include <stdbool.h>
#include <stdint.h>

#include "maxrtos/arch/cortex_m7/mpu.h"
#include "maxrtos/kernel/frame.h"
#include "maxrtos/kernel/health_monitor.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/queue_port.h"
#include "maxrtos/kernel/sampling_port.h"

#include "sim_target.h"

#define SIM_MAX_PARTITIONS              ( 4U )
#define SIM_MAX_PROCESSES_PER_PARTITION ( 4U )
#define SIM_MAX_PORTS                   ( 4U )

/* Virtual memory map (same addresses as the Nucleo-H753ZI demo). */
#define SIM_DTCM_BASE ( 0x20000000UL )
#define SIM_DTCM_SIZE ( 0x00020000UL )
#define SIM_SRAM_BASE ( 0x24000000UL )
#define SIM_SRAM_SIZE ( 0x00100000UL )
#define SIM_KERNEL_GUARD                                                       \
    ( SIM_DTCM_BASE + 0x100UL ) /* a word of kernel data                       \
                                 */

#define SIM_STACK_BYTES ( 32U * 1024U )

/* Kernel tick period of the simulated system. */
#define SIM_TICK_NS    ( 1000000U )
#define SIM_TICKS( n ) ( ( maxrtos_time_t ) ( n ) * SIM_TICK_NS )

typedef struct
{
    void ( *entry )( void * );
    void * arg;
    uint8_t priority;

    /* Periodic release interval and deadline, in ticks (0 = none). */
    uint32_t period;
    uint32_t time_capacity;
} sim_process_spec_t;

typedef struct
{
    sim_process_spec_t process[ SIM_MAX_PROCESSES_PER_PARTITION ];
    uint32_t process_count;

    /* A system partition runs privileged; application partitions (the
     * default) never do. */
    bool system;

    /* Health monitor action per fault class; MAXRTOS_HM_ACTION_COUNT means
     * "use the generator default" (restart_process). */
    maxrtos_hm_action_t action[ MAXRTOS_FAULT_COUNT ];
} sim_partition_spec_t;

typedef struct
{
    uint32_t message_size;
    uint32_t capacity;
    uint32_t sender_mask;   /* bit n set: partition n may send */
    uint32_t receiver_mask; /* bit n set: partition n may receive */
} sim_port_spec_t;

typedef struct
{
    uint32_t message_size;
    uint32_t writer_mask; /* bit n set: partition n may write */
    uint32_t reader_mask; /* bit n set: partition n may read */
} sim_sampling_spec_t;

typedef struct
{
    sim_partition_spec_t partition[ SIM_MAX_PARTITIONS ];
    uint32_t partition_count;

    maxrtos_frame_slot_t slot[ 8 ];
    uint32_t slot_count;

    sim_port_spec_t port[ SIM_MAX_PORTS ];
    uint32_t port_count;

    sim_sampling_spec_t sampling[ SIM_MAX_PORTS ];
    uint32_t sampling_count;
} sim_system_spec_t;

typedef struct
{
    maxrtos_partition_table_t table;
    maxrtos_frame_schedule_t frame;
    maxrtos_mpu_config_t mpu;
    maxrtos_health_monitor_t hm;
    maxrtos_frame_slot_t slots[ 8 ];

    uint32_t domain_base[ SIM_MAX_PARTITIONS ];
    uint32_t domain_size[ SIM_MAX_PARTITIONS ];
    maxrtos_process_id_t process_id[ SIM_MAX_PARTITIONS ]
                                   [ SIM_MAX_PROCESSES_PER_PARTITION ];

    /* Ports are named by ID; the kernel holds them. */
    maxrtos_queue_port_id_t port_id[ SIM_MAX_PORTS ];
    maxrtos_sampling_port_id_t sampling_id[ SIM_MAX_PORTS ];
} sim_system_t;

/** Fill a spec with the default health-monitor policy for every partition. */
void sim_spec_defaults( sim_system_spec_t * spec );

/** The system built by the last sim_build() (valid until the next). */
sim_system_t * sim_system( void );

/**
 * Reset the virtual target and build the system described by spec.
 * Aborts the current test case (SIM_REQUIRE) if any production API rejects
 * the configuration.
 */
void sim_build( sim_system_spec_t const * spec );

/** Two-partition system used by most scenarios: 5 and 3 tick slots. */
void sim_spec_two_partitions(
    sim_system_spec_t * spec,
    void ( *p0_entry )( void * ),
    void ( *p1_entry )( void * ) );

#endif /* MAXRTOS_SIM_SYSTEM_H */
