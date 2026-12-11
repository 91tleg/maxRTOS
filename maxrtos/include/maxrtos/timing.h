/**
 * @file timing.h
 * @brief Periodic and timed waits. Times are in nanoseconds.
 *
 * Set a periodic process's period and time capacity with
 * maxrtos_process_set_timing(), then call maxrtos_periodic_wait() at the end
 * of every release.
 */

#ifndef MAXRTOS_TIMING_H
#define MAXRTOS_TIMING_H

#include "maxrtos/status.h"
#include "maxrtos/types.h"

/**
 * @brief Finish this release and wait for the next.
 *
 * Returns at once if the next release is already due.
 *
 * @return
 *     MAXRTOS_OK once the next release has begun.
 *     MAXRTOS_ERR_INVALID_STATE if the caller is not periodic.
 */
maxrtos_status_t maxrtos_periodic_wait( void );

/**
 * @brief Wait at least delay, counted from the next tick.
 *
 * A tick that is due but not yet handled counts, so the wait can be that much
 * shorter.
 *
 * A delay of 0 yields to a READY process of equal or higher priority in the
 * partition. Equal priorities are not time sliced, so this is how they take
 * turns.
 *
 * @param[in] delay
 *     Nanoseconds. Negative values, including MAXRTOS_TIMEOUT_INFINITE, are
 *     rejected.
 *
 * @return
 *     MAXRTOS_OK once the delay has passed.
 *     MAXRTOS_ERR_INVALID_ARG if delay is negative.
 *     MAXRTOS_ERR_OVERFLOW if the wake-up time does not fit the clock.
 */
maxrtos_status_t maxrtos_timed_wait( maxrtos_time_t delay );

/** @brief Nanoseconds since the scheduler started, in whole ticks. */
maxrtos_time_t maxrtos_get_time( void );

#endif /* MAXRTOS_TIMING_H */
