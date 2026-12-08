/**
 * @file semaphore.h
 * @brief Kernel interface for intra-partition counting semaphores.
 *
 * A maximum of 1 gives a binary semaphore. There is no owner, so any process of
 * the partition may signal.
 */

#ifndef MAXRTOS_KERNEL_SEMAPHORE_H
#define MAXRTOS_KERNEL_SEMAPHORE_H

#include <stdint.h>

#include "maxrtos/status.h"
#include "maxrtos/semaphore.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/process.h"

/**
 * @brief Free every semaphore. Call only while no process is blocked on one.
 */
void maxrtos_semaphore_pool_init( void );

/**
 * @brief Create a semaphore for a partition, before the scheduler starts.
 *
 * max_value is at least 1, and initial_value does not exceed it.
 */
maxrtos_status_t maxrtos_semaphore_create(
    maxrtos_partition_id_t partition_id,
    uint32_t initial_value,
    uint32_t max_value,
    maxrtos_semaphore_id_t * out_id );

/**
 * @brief Take one unit for the running process current_id.
 *
 * timeout is in nanoseconds: 0 does not wait.
 *
 * @return As maxrtos_kernel_mutex_lock().
 */
maxrtos_status_t maxrtos_kernel_semaphore_wait(
    maxrtos_semaphore_id_t id,
    maxrtos_time_t timeout,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t current_id,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Give one unit, to the best waiter if any.
 *
 * Does not reschedule: the architecture layer does, after the system call.
 *
 * @return MAXRTOS_ERR_OVERFLOW if the count is already at its maximum.
 */
maxrtos_status_t maxrtos_kernel_semaphore_signal(
    maxrtos_semaphore_id_t id,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t current_id );

/** @brief The count, or 0 if id is invalid. For tests and diagnostics. */
uint32_t maxrtos_kernel_semaphore_count( maxrtos_semaphore_id_t id );

/**
 * @brief Read a semaphore's value, maximum and number of waiters.
 *
 * The architecture layer must already have validated out_status.
 */
maxrtos_status_t maxrtos_kernel_semaphore_get_status(
    maxrtos_semaphore_id_t id,
    maxrtos_process_id_t current_id,
    maxrtos_semaphore_status_t * out_status );

#endif /* MAXRTOS_KERNEL_SEMAPHORE_H */
