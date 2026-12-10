/**
 * @file sim_target.h
 * @brief Virtual Cortex-M7 target for the simulator tests.
 *
 * Each process is a host thread, and one runs at a time. Time passes only in
 * sim_cpu_work(), system calls and idle, so runs are deterministic. Memory
 * accesses are checked against a model of the MPU.
 */

#ifndef MAXRTOS_SIM_TARGET_H
#define MAXRTOS_SIM_TARGET_H

#include <stdbool.h>
#include <stdint.h>

#include "sim_mpu_regs.h"

#include "maxrtos/kernel/health_monitor.h"
#include "maxrtos/kernel/process.h"
#include "maxrtos/status.h"

#define SIM_CYCLES_PER_TICK ( 1000U )
#define SIM_SVC_CYCLES      ( 20U )
#define SIM_MAX_TICKS       ( 200000U )

/** Reported when the idle context ran. */
#define SIM_IDLE ( -1 )

/** Reset the kernel and the simulator. */
void sim_reset( void );

/** Safe to call repeatedly. */
void sim_shutdown( void );

/** Start the scheduler and run. False if the system halted first. */
bool sim_start( uint32_t ticks );

bool sim_run( uint32_t ticks );

bool sim_halted( void );

/** NULL if not halted. */
char const * sim_halt_reason( void );

/** A violation means a driver programmed the model illegally. */
uint32_t sim_model_violations( void );
void sim_report_model_violation( char const * message );

/** Back a virtual range with zeroed memory. */
void * sim_mem_map(
    char const * name,
    uint32_t virtual_base,
    uint32_t size );

/** NULL if the range is not fully mapped. */
void * sim_mem_ptr(
    uint32_t address,
    uint32_t length );

/** 0 if the pointer is not into mapped memory. */
uint32_t sim_ptr_to_uaddr( void const * pointer );

/** Consume CPU cycles; may take SysTick and switch context. */
void sim_cpu_work( uint32_t cycles );

/** A process that spins without yielding. */
void sim_entry_spin( void * arg );

/**
 * Access memory as the running context. A denied access raises a MemManage
 * fault, and returns false if the context survives it.
 */
bool sim_write32(
    uint32_t address,
    uint32_t value );
bool sim_read32(
    uint32_t address,
    uint32_t * out_value );

void sim_fault( maxrtos_fault_type_t type );

/** System calls with raw register values, to pass bad pointers. */
maxrtos_status_t sim_queue_send_raw(
    uint32_t port,
    uint32_t message,
    uint32_t size,
    maxrtos_time_t timeout );
maxrtos_status_t sim_queue_receive_raw(
    uint32_t port,
    uint32_t buffer,
    uint32_t size,
    maxrtos_time_t timeout );
uint32_t sim_queue_count_raw( uint32_t port );
maxrtos_status_t sim_sampling_write_raw(
    uint32_t port,
    uint32_t message,
    uint32_t size );
maxrtos_status_t sim_sampling_read_raw(
    uint32_t port,
    uint32_t buffer,
    uint32_t size );

/** Fault whatever is running at that tick. */
void sim_inject_fault_at_tick(
    uint32_t tick,
    maxrtos_fault_type_t type );

/** SysTick exceptions taken so far. */
uint32_t sim_tick( void );

/** The partition that ran after a tick (0 is scheduler start). */
int32_t sim_partition_at_tick( uint32_t tick );

/** MAXRTOS_INVALID_PROCESS_ID for idle. */
maxrtos_process_id_t sim_process_at_tick( uint32_t tick );

uint32_t sim_context_switches( void );

/** NULL before the first process starts. */
maxrtos_process_control_block_t * sim_current_process( void );

void sim_mpu_reset( void );
bool sim_mpu_enabled( void );
uint32_t sim_mpu_write_count( void );

bool sim_mpu_access_ok(
    uint32_t address,
    uint32_t length,
    bool write,
    bool privileged );

/** The region's TEX, S, C and B bits. */
uint32_t sim_mpu_region_attributes( uint32_t region );

bool sim_mpu_region_info(
    uint32_t region,
    uint32_t * base,
    uint32_t * size,
    uint32_t * access );

#endif /* MAXRTOS_SIM_TARGET_H */
