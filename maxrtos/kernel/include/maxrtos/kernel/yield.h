/**
 * @file yield.h
 * @brief Interface for kernel-level process yield operations.
 */

#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/process.h"

/**
 * @brief Give up the CPU to a ready process of equal or higher priority.
 *
 * The caller goes behind its peers and the chosen process becomes RUNNING.
 *
 * @param[in,out] table
 *     Pointer to the initialized partition table instance.
 *
 * @param[in,out] current
 *     The running process.
 *
 * @return
 *     The process to switch to, or NULL if @p current keeps the CPU: nothing
 *     of its priority or higher is ready, its partition is halted, or it is
 *     not running.
 *
 * @pre table and current are not NULL, and current belongs to a partition of
 *      table. Not checked: this is on the context switch path.
 */
maxrtos_process_control_block_t * maxrtos_kernel_yield(
    maxrtos_partition_table_t * table,
    maxrtos_process_control_block_t * current );
