/**
 * @file ipc_block.h
 * @brief Blocking, wake-up and timeout shared by queue ports, buffers,
 *        mutexes and semaphores. Nothing here switches context.
 */

#ifndef MAXRTOS_KERNEL_IPC_BLOCK_H
#define MAXRTOS_KERNEL_IPC_BLOCK_H

#include "maxrtos/status.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/waitlist.h"
#include "maxrtos/kernel/ipc_operation.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/scheduler.h"
#include "maxrtos/kernel/process.h"

/**
 * @brief Block the running process on waitlist and dispatch a replacement.
 *
 * wake_time is MAXRTOS_TIME_NONE for no timeout. *out_next_id is
 * MAXRTOS_INVALID_PROCESS_ID if no other process is READY: the CPU idles.
 */
maxrtos_status_t maxrtos_ipc_block_current(
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t current_id,
    maxrtos_waitlist_t * waitlist,
    maxrtos_time_t wake_time,
    maxrtos_ipc_operation_t const * op,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Take a process off the wait list it is on, if any, and clear its
 *        wait: the IPC operation and the timeout.
 */
void maxrtos_ipc_cancel_wait( maxrtos_process_control_block_t * pcb );

/**
 * @brief Take the first waiter off waitlist. It stays BLOCKED until
 *        maxrtos_ipc_resolve().
 */
maxrtos_status_t maxrtos_ipc_wake_one(
    maxrtos_waitlist_t * waitlist,
    maxrtos_process_id_t * out_id,
    maxrtos_ipc_operation_t * out_op );

/** @brief Like maxrtos_ipc_wake_one(), for the given waiter. */
maxrtos_status_t maxrtos_ipc_take_waiter(
    maxrtos_waitlist_t * waitlist,
    maxrtos_process_id_t id,
    maxrtos_ipc_operation_t * out_op );

/**
 * @brief Make a waiter READY, with result as its system call's return value.
 *
 * It must already be off its wait list. It joins the ready queue of its own
 * partition, which may not be the caller's.
 */
maxrtos_status_t maxrtos_ipc_resolve(
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t id,
    maxrtos_status_t result );

/** @brief Resume expired waits with MAXRTOS_ERR_TIMEOUT. Returns how many. */
size_t maxrtos_ipc_expire_timeouts(
    maxrtos_partition_table_t * table,
    maxrtos_time_t now );

#endif /* MAXRTOS_KERNEL_IPC_BLOCK_H */
