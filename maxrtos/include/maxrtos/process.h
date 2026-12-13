/**
 * @file process.h
 * @brief Public process creation interface.
 */

#ifndef MAXRTOS_PROCESS_H
#define MAXRTOS_PROCESS_H

#include <stddef.h>
#include <stdint.h>

#include "maxrtos/status.h"
#include "maxrtos/types.h"

typedef void ( *maxrtos_process_entry_t )( void * arg );

/**
 * @brief Create a process that is READY when the scheduler starts.
 *
 * Call it from startup code, after maxrtos_config_init() and before
 * maxrtos_scheduler_start(). A running process cannot call it, and a process
 * created after the scheduler has started is not scheduled.
 *
 * The caller owns the stack. Priority 0 is the highest. The process runs
 * with its partition's privilege level.
 *
 * @param[out] out_id  The new process's ID.
 *
 * @return MAXRTOS_OK on success.
 * @return MAXRTOS_ERR_INVALID_ARG for a NULL pointer, a zero stack size, or a
 *         partition or priority out of range.
 * @return MAXRTOS_ERR_POOL_FULL if every process slot is in use.
 */
maxrtos_status_t maxrtos_process_create(
    uint8_t * stack_base,
    size_t stack_size,
    maxrtos_partition_id_t partition_id,
    uint8_t priority,
    maxrtos_process_entry_t entry,
    void * entry_arg,
    maxrtos_process_id_t * out_id );

#endif /* MAXRTOS_PROCESS_H */
