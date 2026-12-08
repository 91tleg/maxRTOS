/**
 * @file timing.h
 * @brief Periodic release and deadline supervision (ARINC 653 PERIOD and
 *        TIME_CAPACITY).
 *
 * The time capacity is a wall-clock deadline from each release, not a CPU
 * budget, met by calling maxrtos_periodic_wait(). The kernel records a miss and
 * the architecture layer raises MAXRTOS_FAULT_DEADLINE_EXCEEDED to the health
 * monitor.
 */

#ifndef MAXRTOS_KERNEL_TIMING_H
#define MAXRTOS_KERNEL_TIMING_H

#include <stdbool.h>
#include <stddef.h>

#include "maxrtos/status.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/process.h"

/**
 * @brief Set a process's period and time capacity, in nanoseconds.
 *
 * period is a whole number of ticks, or 0 for aperiodic. time_capacity is 0 for
 * no deadline and may not exceed a non-zero period.
 */
maxrtos_status_t maxrtos_process_set_timing(
    maxrtos_process_id_t id,
    maxrtos_time_t period,
    maxrtos_time_t time_capacity );

/** @brief Start a new release at now, for a process that (re)starts. */
void maxrtos_process_rearm_timing(
    maxrtos_process_control_block_t * pcb,
    maxrtos_time_t now );

/**
 * @brief Complete the running process's release and wait for the next.
 *
 * Returns MAXRTOS_OK without blocking on an overrun, otherwise MAXRTOS_PENDING.
 * *out_next_id is then MAXRTOS_INVALID_PROCESS_ID if the CPU should idle.
 */
maxrtos_status_t maxrtos_kernel_periodic_wait(
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t id,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Block the running process for delay nanoseconds.
 *
 * A delay of 0 returns MAXRTOS_OK without blocking. Negative delays, including
 * infinite, are rejected: nothing would end the wait. MAXRTOS_PENDING and
 * *out_next_id are as for maxrtos_kernel_periodic_wait().
 */
maxrtos_status_t maxrtos_kernel_timed_wait(
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t id,
    maxrtos_time_t delay,
    maxrtos_process_id_t * out_next_id );

/** @brief Release due periodic and timed waits. Returns how many. */
size_t maxrtos_kernel_release_periodic(
    maxrtos_partition_table_t * table,
    maxrtos_time_t now );

/**
 * @brief Record and disarm missed deadlines, skipping suspended processes
 *        and halted partitions. Returns how many.
 */
size_t maxrtos_kernel_check_deadlines(
    maxrtos_partition_table_t const * table,
    maxrtos_time_t now );

/** @brief Take one miss, lowest process ID first. False if none. */
bool maxrtos_kernel_take_deadline_miss( maxrtos_process_id_t * out_id );

/** @brief Re-arm every process from time zero, at scheduler start. */
void maxrtos_kernel_rearm_all_timing( void );

/** @brief Forget recorded misses. Called when the process pool is reset. */
void maxrtos_kernel_timing_reset( void );

/**
 * @brief Call whenever a wake_time or deadline_time is set, or the tick
 *        handler may skip it.
 */
void maxrtos_kernel_timing_note_due( maxrtos_time_t time );

bool maxrtos_kernel_timing_is_due( maxrtos_time_t now );

void maxrtos_kernel_timing_refresh_due( void );

#endif /* MAXRTOS_KERNEL_TIMING_H */
