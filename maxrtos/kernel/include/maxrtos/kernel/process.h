/**
 * @file process.h
 * @brief Process control block and process lifecycle. Nothing here changes
 *        ready queues or switches context.
 */

#ifndef MAXRTOS_KERNEL_PROCESS_H
#define MAXRTOS_KERNEL_PROCESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "maxrtos/status.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/ipc_operation.h"
#include "maxrtos/kernel/waitlist.h"

typedef enum
{
    MAXRTOS_PROCESS_STATE_UNUSED = 0U,
    MAXRTOS_PROCESS_STATE_READY,
    MAXRTOS_PROCESS_STATE_RUNNING,
    MAXRTOS_PROCESS_STATE_BLOCKED,
    MAXRTOS_PROCESS_STATE_SUSPENDED
} maxrtos_process_state_t;

typedef void ( *maxrtos_process_entry_t )( void * arg );

/**
 * @brief Process control block.
 *
 * The context switch reaches stack_pointer, stack_base and stack_size at
 * offsets 0, 4 and 8: keep them first.
 */
typedef struct process_control_block_s
{
    void * stack_pointer;
    uint8_t * stack_base;
    size_t stack_size;

    maxrtos_process_id_t id;
    maxrtos_partition_id_t partition_id;

    /**
     * 0 is highest. Raised above base_priority only by priority inheritance.
     */
    uint8_t priority;

    uint8_t base_priority;
    maxrtos_process_state_t state;

    /** End of the current timed wait, or MAXRTOS_TIME_NONE. */
    maxrtos_time_t wake_time;

    /** Wait list the process is blocked on, or NULL. */
    maxrtos_waitlist_t * waitlist;

    /** The blocked operation; kind is MAXRTOS_IPC_OP_NONE when none. */
    maxrtos_ipc_operation_t ipc_operation;

    /**
     * Return value of a completed blocking call, written into the process's
     * context when it is next restored if ipc_result_pending.
     */
    maxrtos_status_t ipc_result;

    bool ipc_result_pending;

    /**
     * @brief Periodic release and deadline supervision (ARINC 653 PERIOD
     *        and TIME_CAPACITY). See maxrtos/kernel/timing.h.
     *
     * In nanoseconds. A period of 0 is aperiodic, and a time_capacity of 0 has
     * no deadline.
     */
    maxrtos_time_t period;
    maxrtos_time_t time_capacity;
    maxrtos_time_t release_time;
    maxrtos_time_t deadline_time;
    bool periodic_waiting;
    bool timed_waiting;
    /** Restarted, and waiting for its next release to begin. */
    bool restart_waiting;
    uint32_t deadline_misses;

    maxrtos_process_entry_t entry;
    void * entry_arg;
} maxrtos_process_control_block_t;

/** @brief Free every slot. Call before any other process function. */
void maxrtos_process_pool_init( void );

/**
 * @brief Create a READY process. It is not yet in a ready queue.
 *
 * The caller owns the stack. Priority 0 is highest. The process runs with its
 * partition's privilege level.
 */
maxrtos_status_t maxrtos_process_create(
    uint8_t * stack_base,
    size_t stack_size,
    maxrtos_partition_id_t partition_id,
    uint8_t priority,
    maxrtos_process_entry_t entry,
    void * entry_arg,
    maxrtos_process_id_t * out_id );

/** @brief The process's control block, or NULL if id is not allocated. */
maxrtos_process_control_block_t * maxrtos_process_get(
    maxrtos_process_id_t id );

/** @brief Set the state only: ready queues are not touched. */
maxrtos_status_t maxrtos_process_set_state(
    maxrtos_process_id_t id,
    maxrtos_process_state_t new_state );

#endif /* MAXRTOS_KERNEL_PROCESS_H */
