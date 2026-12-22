/**
 * @file tick.h
 * @brief Kernel time and frame-based dispatch.
 */

#ifndef MAXRTOS_KERNEL_TICK_H
#define MAXRTOS_KERNEL_TICK_H

#include "maxrtos/status.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/frame.h"
#include "maxrtos/kernel/partition.h"

/**
 * @brief Advance the time by one tick, and dispatch a process in the
 *        partition whose slot it is. Called from the tick timer.
 *
 * @return MAXRTOS_OK, or MAXRTOS_ERR_INVALID_ARG for a NULL argument.
 */
maxrtos_status_t maxrtos_kernel_on_tick(
    maxrtos_frame_schedule_t const * sched,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Like maxrtos_kernel_on_tick(), but the time does not advance. For
 *        scheduler start.
 */
maxrtos_status_t maxrtos_kernel_dispatch_slot(
    maxrtos_frame_schedule_t const * sched,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Set the tick period in nanoseconds, before the scheduler starts. It
 *        must match the period of the timer that calls
 *        maxrtos_kernel_on_tick().
 */
void maxrtos_kernel_tick_period_set( uint32_t period_ns );

/** @brief The tick period in nanoseconds, or 0 if it is not set. */
uint32_t maxrtos_kernel_tick_period( void );

/**
 * @brief The partition that owns the current slot, or
 *        MAXRTOS_INVALID_PARTITION_ID before the first dispatch.
 */
maxrtos_partition_id_t maxrtos_kernel_slot_partition( void );

/** @brief Nanoseconds since the scheduler started. */
maxrtos_time_t maxrtos_kernel_time_now( void );

/**
 * @brief Convert a relative timeout into an absolute wake time.
 *
 * The wake time is now + one tick + timeout, or now for a timeout of 0, or
 * MAXRTOS_TIME_NONE for MAXRTOS_TIMEOUT_INFINITE.
 *
 * @return
 *     MAXRTOS_OK on success.
 *     MAXRTOS_ERR_INVALID_ARG if out_wake_time is NULL, or timeout is
 *     negative and not MAXRTOS_TIMEOUT_INFINITE.
 *     MAXRTOS_ERR_OVERFLOW if the wake time would reach MAXRTOS_TIME_NONE.
 */
maxrtos_status_t maxrtos_kernel_time_after(
    maxrtos_time_t timeout,
    maxrtos_time_t * out_wake_time );

/**
 * @brief Reset the time to zero, keeping the tick period.
 *
 * Wake times already recorded are not adjusted, so do not call it while a
 * process is blocked with a timeout.
 */
void maxrtos_kernel_tick_reset( void );

/** @brief Set the time and start a major frame there. For tests. */
void maxrtos_kernel_time_set( maxrtos_time_t now );

#endif /* MAXRTOS_KERNEL_TICK_H */
