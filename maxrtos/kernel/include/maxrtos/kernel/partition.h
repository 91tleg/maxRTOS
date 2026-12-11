/**
 * @file partition.h
 * @brief Partition scheduler state and dispatch.
 */

#ifndef MAXRTOS_KERNEL_PARTITION_H
#define MAXRTOS_KERNEL_PARTITION_H

#include <stdbool.h>
#include <stdint.h>

#include "maxrtos/status.h"
#include "maxrtos/config.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/process.h"
#include "maxrtos/kernel/scheduler.h"

/**
 * @brief Partition scheduler state, indexed by partition ID.
 *
 * current_id is MAXRTOS_INVALID_PROCESS_ID when the partition has no running
 * process. A halted partition is never dispatched.
 */
typedef struct maxrtos_partition_table_s
{
    maxrtos_scheduler_context_t scheduler_ctx[ MAXRTOS_MAX_PARTITIONS ];
    maxrtos_process_id_t current_id[ MAXRTOS_MAX_PARTITIONS ];
    bool halted[ MAXRTOS_MAX_PARTITIONS ];
} maxrtos_partition_table_t;

/** @brief Empty every partition: no processes, none halted. */
maxrtos_status_t maxrtos_partition_table_init(
    maxrtos_partition_table_t * table );

/** @brief Add a READY process to its partition's ready queue. */
maxrtos_status_t maxrtos_partition_add_process(
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t id );

/**
 * @brief Let a READY process of strictly higher priority preempt.
 *
 * Equal priorities are not time sliced.
 *
 * @return MAXRTOS_ERR_QUEUE_EMPTY if there is nothing to run.
 * MAXRTOS_ERR_PARTITION_HALTED if the partition is halted.
 */
maxrtos_status_t maxrtos_partition_dispatch(
    maxrtos_partition_table_t * table,
    maxrtos_partition_id_t partition_id,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Like maxrtos_partition_dispatch(), but a process of equal priority
 *        runs too, and the caller goes behind it.
 */
maxrtos_status_t maxrtos_partition_yield(
    maxrtos_partition_table_t * table,
    maxrtos_partition_id_t partition_id,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief The fast yield, for the context switch path.
 *
 * @return The process to switch to, or NULL if @p current keeps the CPU.
 *
 * @pre table and current are not NULL. Not checked.
 */
maxrtos_process_control_block_t * maxrtos_partition_yield_current(
    maxrtos_partition_table_t * table,
    maxrtos_process_control_block_t * current );

/**
 * @brief Block the running process and dispatch its replacement.
 *
 * *out_next_id is MAXRTOS_INVALID_PROCESS_ID if no other process is READY: the
 * CPU idles.
 */
maxrtos_status_t maxrtos_partition_block_and_dispatch(
    maxrtos_partition_table_t * table,
    maxrtos_partition_id_t partition_id,
    maxrtos_process_id_t blocking_id,
    maxrtos_process_id_t * out_next_id );

/** @brief Make a process READY and queue it in its partition. */
maxrtos_status_t maxrtos_partition_ready_process(
    maxrtos_partition_table_t * table,
    maxrtos_partition_id_t partition_id,
    maxrtos_process_id_t id );

/**
 * @brief Change a process's effective priority, for priority inheritance.
 *
 * A queued process moves to the tail of its new priority. base_priority is not
 * touched.
 */
maxrtos_status_t maxrtos_partition_set_process_priority(
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t id,
    uint8_t priority );

#endif /* MAXRTOS_KERNEL_PARTITION_H */
