/**
 * @file dispatch.h
 * @brief Picks the next process and updates process states.
 *
 * The context switch itself is architecture code.
 */

#ifndef MAXRTOS_KERNEL_DISPATCH_H
#define MAXRTOS_KERNEL_DISPATCH_H

#include "maxrtos/status.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/scheduler.h"

/**
 * @brief Preempt the running process if a higher priority one is READY.
 *
 * The preempted process goes to the head of its priority's queue. Equal
 * priorities are not time sliced.
 *
 * @param[in] ctx
 *     One partition's ready queues.
 *
 * @param[in] current_id
 *     The RUNNING process, or MAXRTOS_INVALID_PROCESS_ID if there is none.
 *
 * @param[out] out_next_id
 *     The process to run; current_id if nothing outranks it.
 *
 * @return
 *     MAXRTOS_OK if a process was selected.
 *     MAXRTOS_ERR_INVALID_ARG if out_next_id is NULL.
 *     MAXRTOS_ERR_QUEUE_EMPTY if there is no current or READY process.
 *     MAXRTOS_ERR_INVALID_ID or MAXRTOS_ERR_INVALID_STATE for a bad process.
 *     MAXRTOS_ERR_QUEUE_FULL if the current process cannot be requeued.
 */
maxrtos_status_t maxrtos_kernel_dispatch(
    maxrtos_scheduler_context_t * ctx,
    maxrtos_process_id_t current_id,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Like maxrtos_kernel_dispatch(), but also gives way to a READY process
 *        of equal priority, and goes to the back of the queue.
 */
maxrtos_status_t maxrtos_kernel_dispatch_yield(
    maxrtos_scheduler_context_t * ctx,
    maxrtos_process_id_t current_id,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Block the running process and pick another to run.
 *
 * The blocked process is not requeued: something else must make it READY.
 *
 * @param[in,out] ctx
 *     The process's partition ready queues.
 *
 * @param[in] blocking_id
 *     The RUNNING process to block.
 *
 * @param[out] out_next_id
 *     The process to run instead.
 *
 * @return
 *     MAXRTOS_OK on success.
 *     MAXRTOS_ERR_INVALID_ARG for a NULL or invalid argument.
 *     MAXRTOS_ERR_INVALID_ID if blocking_id is not allocated.
 *     MAXRTOS_ERR_INVALID_STATE if it is not RUNNING.
 *     MAXRTOS_ERR_QUEUE_EMPTY if nothing else is READY. It is then not
 *     blocked.
 */
maxrtos_status_t maxrtos_kernel_block_and_dispatch(
    maxrtos_scheduler_context_t * ctx,
    maxrtos_process_id_t blocking_id,
    maxrtos_process_id_t * out_next_id );

#endif /* MAXRTOS_KERNEL_DISPATCH_H */
