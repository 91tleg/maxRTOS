/**
 * @file timing.h
 * @brief Public application-facing periodic process interface.
 *
 * Configure a process's period and time capacity with
 * maxrtos_process_set_timing() (maxrtos/kernel/timing.h) after creating it;
 * the generated header supplies PROCESS_PERIOD_NS_<name> and
 * PROCESS_TIME_CAPACITY_NS_<name>. Then call maxrtos_periodic_wait() at the
 * end of every release. maxrtos_timed_wait() waits for a duration and
 * maxrtos_get_time() reads the time. Times are in nanoseconds.
 */

#ifndef MAXRTOS_TIMING_H
#define MAXRTOS_TIMING_H

#include "maxrtos/status.h"
#include "maxrtos/types.h"

/**
 * @brief Complete the current release and wait for the next.
 *
 * Meets the current release's deadline and blocks the calling process until
 * its next release. If that release is already due (an overrun) the call
 * returns at once. While the process waits, the CPU runs the partition's other
 * processes, or idles.
 *
 * @return
 *     MAXRTOS_OK once the next release has begun.
 *     MAXRTOS_ERR_INVALID_STATE if the caller is not periodic.
 */
maxrtos_status_t maxrtos_periodic_wait( void );

/**
 * @brief Wait for a duration.
 *
 * Blocks the calling process until maxrtos_get_time() has advanced by at
 * least delay. The time moves in whole ticks, so a delay is rounded up to
 * ticks. The call falls somewhere inside a tick, so the real time waited can
 * be up to one tick less than that. While the process waits the CPU runs the
 * partition's other processes, or idles. The process runs again once it is
 * READY and its partition's slot is on.
 *
 * A delay of 0 does not wait. It is a rescheduling point: READY processes of
 * the same priority run first, and the caller goes behind them, exactly as
 * for maxrtos_yield().
 *
 * @param[in] delay
 *     Nanoseconds to wait. Negative values, including
 *     MAXRTOS_TIMEOUT_INFINITE, are rejected.
 *
 * @return
 *     MAXRTOS_OK once the delay has passed (or at once for a delay of 0).
 *     MAXRTOS_ERR_INVALID_ARG if delay is negative.
 *     MAXRTOS_ERR_OVERFLOW if the wake-up time does not fit the clock.
 */
maxrtos_status_t maxrtos_timed_wait( maxrtos_time_t delay );

/**
 * @brief Read the system time.
 *
 * @return Nanoseconds since the scheduler started. It advances by the tick
 *     period on every tick.
 */
maxrtos_time_t maxrtos_get_time( void );

#endif /* MAXRTOS_TIMING_H */
