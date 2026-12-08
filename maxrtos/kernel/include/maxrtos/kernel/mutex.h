/**
 * @file mutex.h
 * @brief Kernel interface for intra-partition mutexes.
 *
 * A mutex belongs to one partition: partitions never run concurrently, so
 * sharing one between them has no meaning. Its state is kernel memory, and
 * processes name it by handle.
 *
 * Not recursive, and only the owner may unlock. A released mutex goes straight
 * to the highest-priority waiter, FIFO among equals. Restarting a process
 * releases its mutexes.
 *
 * Priority inheritance: a holder runs at the priority of its most urgent
 * waiter, transitively along a chain of blocked holders.
 */

#ifndef MAXRTOS_KERNEL_MUTEX_H
#define MAXRTOS_KERNEL_MUTEX_H

#include "maxrtos/status.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/process.h"

/** @brief Free every mutex. Call only while no process is blocked on one. */
void maxrtos_mutex_pool_init( void );

/** @brief Create a mutex for a partition, before the scheduler starts. */
maxrtos_status_t maxrtos_mutex_create(
    maxrtos_partition_id_t partition_id,
    maxrtos_mutex_id_t * out_id );

/**
 * @brief Lock a mutex for the running process current_id.
 *
 * timeout is in nanoseconds: 0 is a try-lock.
 *
 * @return MAXRTOS_OK if locked. MAXRTOS_PENDING if blocked: run *out_next_id,
 * and the result is delivered on resume. MAXRTOS_ERR_TIMEOUT if the mutex is
 * held and the caller cannot wait: timeout 0, or no other process in its
 * partition is READY.
 */
maxrtos_status_t maxrtos_kernel_mutex_lock(
    maxrtos_mutex_id_t id,
    maxrtos_time_t timeout,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t current_id,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Unlock a mutex and hand it to the best waiter, if any.
 *
 * Does not reschedule: the architecture layer does, after the system call.
 */
maxrtos_status_t maxrtos_kernel_mutex_unlock(
    maxrtos_mutex_id_t id,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t current_id );

/** @brief Release every mutex a process owns, for fault recovery. */
void maxrtos_kernel_mutex_release_all(
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t process_id );

/**
 * @brief Recompute inherited priorities after a waiter left other than by
 *        unlock: a timeout or a restart.
 */
void maxrtos_kernel_mutex_refresh_priorities(
    maxrtos_partition_table_t * table );

/** @brief The owner, or MAXRTOS_INVALID_PROCESS_ID if unlocked or invalid. */
maxrtos_process_id_t maxrtos_kernel_mutex_owner( maxrtos_mutex_id_t id );

#endif /* MAXRTOS_KERNEL_MUTEX_H */
