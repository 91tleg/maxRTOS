/**
 * @file irq.h
 * @brief Interrupt lines owned by partitions. No hardware access.
 *
 * A line is armed while its owner wants the next interrupt. The architecture
 * layer enables it in the interrupt controller only while it is armed and its
 * owner's slot is running. Firing disarms it, so a line interrupts at most
 * once for each wait.
 */

#ifndef MAXRTOS_KERNEL_IRQ_H
#define MAXRTOS_KERNEL_IRQ_H

#include <stdbool.h>
#include <stddef.h>

#include "maxrtos/status.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/partition.h"

/** @brief Forget every line. */
void maxrtos_irq_pool_init( void );

/**
 * @brief Give a line to a partition, at configuration time.
 *
 * @return
 *     MAXRTOS_OK on success.
 *     MAXRTOS_ERR_INVALID_ARG if the line or partition is out of range.
 *     MAXRTOS_ERR_INVALID_STATE if the line already has an owner.
 *     MAXRTOS_ERR_POOL_FULL if MAXRTOS_MAX_IRQ_LINES lines are registered.
 */
maxrtos_status_t maxrtos_irq_register(
    maxrtos_irq_t irq,
    maxrtos_partition_id_t partition_id );

/**
 * @brief Arm a line and block the running process until it fires.
 *
 * @return
 *     MAXRTOS_OK if the line had already fired. It is left disarmed.
 *     MAXRTOS_PENDING if the process blocked; see maxrtos_ipc_block_current().
 *     MAXRTOS_ERR_TIMEOUT for a timeout of 0. The line is left armed.
 *     MAXRTOS_ERR_INVALID_ID if the caller's partition does not own the line.
 *     MAXRTOS_ERR_INVALID_STATE if another process is waiting for it.
 */
maxrtos_status_t maxrtos_kernel_irq_wait(
    maxrtos_irq_t irq,
    maxrtos_time_t timeout,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t current_id,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Record that a line fired: disarm it and wake its waiter, or remember
 *        it for the next wait.
 *
 * @param[out] out_partition_id  The owner, if a process was woken.
 *
 * @return
 *     MAXRTOS_OK if a process became READY.
 *     MAXRTOS_ERR_NOT_FOUND if no process was waiting.
 *     MAXRTOS_ERR_INVALID_ID if the line has no owner.
 */
maxrtos_status_t maxrtos_kernel_irq_fired(
    maxrtos_irq_t irq,
    maxrtos_partition_table_t * table,
    maxrtos_partition_id_t * out_partition_id );

/** @brief Disarm the lines a restarted process was the last to wait for. */
void maxrtos_kernel_irq_release_process( maxrtos_process_id_t id );

/** @brief Disarm every line of a halted partition. */
void maxrtos_kernel_irq_release_partition(
    maxrtos_partition_id_t partition_id );

/** @brief Number of registered lines. */
size_t maxrtos_kernel_irq_count( void );

/**
 * @brief The line number of a registered line, and whether it should be
 *        enabled during slot_partition's slot.
 *
 * @return false if index is not less than maxrtos_kernel_irq_count().
 */
bool maxrtos_kernel_irq_line(
    size_t index,
    maxrtos_partition_id_t slot_partition,
    maxrtos_irq_t * out_irq,
    bool * out_enabled );

#endif /* MAXRTOS_KERNEL_IRQ_H */
