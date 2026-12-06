/**
 * @file tick.h
 * @brief Kernel time and frame-based dispatch.
 *
 * The architecture layer calls maxrtos_kernel_on_tick() from its tick timer;
 * the kernel keeps the time.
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
 * @brief Dispatch the first slot of the major frame without advancing the
 *        time. For scheduler start.
 *
 * Parameters and return values are those of maxrtos_kernel_on_tick().
 */
maxrtos_status_t maxrtos_kernel_dispatch_first(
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
 *     Receives now + one tick + timeout (now for a timeout of 0), or
 *     MAXRTOS_TIME_NONE for an infinite timeout.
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
