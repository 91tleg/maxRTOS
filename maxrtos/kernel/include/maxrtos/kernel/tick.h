/**
 * @file tick.h
 * @brief Kernel system tick and frame-based scheduling interface.
 *
 * Provides the kernel-level tick interface used to maintain the
 * authoritative system tick and compose major-frame partition
 * selection with per-partition process dispatch.
 *
 * The kernel owns and advances the system time, by the configured tick
 * period on each tick. The architecture layer signals the kernel when a
 * hardware timer tick occurs; it does not supply or maintain the time.
 *
 * The active partition is determined from the position in the major
 * frame, using the configured frame schedule. The selected partition is then
 * passed to the partition dispatcher to determine the process that
 * shall run.
 */

#ifndef MAXRTOS_KERNEL_TICK_H
#define MAXRTOS_KERNEL_TICK_H

#include "maxrtos/status.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/frame.h"
#include "maxrtos/kernel/partition.h"

/**
 * @brief Select the active partition and dispatch a process within it.
 *
 * @param[in] sched
 *     Initialized frame schedule. Must not be NULL.
 *
 * @param[in,out] table
 *     Initialized partition table. Must not be NULL.
 *
 * @param[out] out_next_id
 *     Receives the ID of the process selected for execution. Must
 *     not be NULL.
 *
 * @return
 *     MAXRTOS_OK on success.
 *     MAXRTOS_ERR_INVALID_ARG if an argument is NULL or invalid.
 */
maxrtos_status_t maxrtos_kernel_on_tick(
    maxrtos_frame_schedule_t const * sched,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Set the length of one tick. Call before the scheduler starts.
 *
 * It must match the period of the timer that calls
 * maxrtos_kernel_on_tick().
 *
 * @param[in] period_ns
 *     Tick period in nanoseconds. Must not be 0.
 */
void maxrtos_kernel_tick_period_set( uint32_t period_ns );

/**
 * @brief Return the tick period in nanoseconds, or 0 if it is not set.
 */
uint32_t maxrtos_kernel_tick_period( void );

/**
 * @brief Return the kernel time.
 *
 * @return Nanoseconds since the scheduler started, advanced by
 *     maxrtos_kernel_on_tick().
 */
maxrtos_time_t maxrtos_kernel_time_now( void );

/**
 * @brief Convert a relative timeout into an absolute wake time.
 *
 * @param[in] timeout
 *     Nanoseconds to wait, or MAXRTOS_TIMEOUT_INFINITE for no deadline.
 *
 * @param[out] out_wake_time
 *     Receives now + timeout, or MAXRTOS_TIME_NONE for an infinite
 *     timeout.
 *
 * @return
 *     MAXRTOS_OK on success.
 *     MAXRTOS_ERR_INVALID_ARG if out_wake_time is NULL, or timeout is
 *     negative and not MAXRTOS_TIMEOUT_INFINITE.
 *     MAXRTOS_ERR_OVERFLOW if the wake time would reach
 *     MAXRTOS_TIME_NONE.
 */
maxrtos_status_t maxrtos_kernel_time_after(
    maxrtos_time_t timeout,
    maxrtos_time_t * out_wake_time );

/**
 * @brief Reset the kernel time to zero. The tick period is kept.
 *
 * The scheduler starts the major frame from time zero, so this is called
 * by maxrtos_kernel_start_scheduler() before the first tick is processed.
 * It is also used to give unit tests a known starting time.
 *
 * Any timed-wait deadline recorded earlier is relative to the old
 * counter and is not adjusted, so this must not be called while
 * processes are blocked with timeouts.
 */
void maxrtos_kernel_tick_reset( void );

/**
 * @brief Set the kernel time and start a major frame there. For tests.
 *
 * Same restriction as maxrtos_kernel_tick_reset().
 *
 * @param[in] now
 *     New time. Must not be negative.
 */
void maxrtos_kernel_time_set( maxrtos_time_t now );

#endif /* MAXRTOS_KERNEL_TICK_H */
