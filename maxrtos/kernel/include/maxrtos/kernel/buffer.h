/**
 * @file buffer.h
 * @brief Kernel interface for intra-partition buffers.
 *
 * A message queue shared by the processes of one partition: any of them may
 * send or receive. Messages have a fixed size. The queuing discipline, FIFO or
 * priority, picks which blocked process is released first.
 */

#ifndef MAXRTOS_KERNEL_BUFFER_H
#define MAXRTOS_KERNEL_BUFFER_H

#include <stddef.h>

#include "maxrtos/status.h"
#include "maxrtos/buffer.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/process.h"

/** @brief Free every buffer. Call only while no process is blocked on one. */
void maxrtos_buffer_pool_init( void );

/** @brief Create a buffer for a partition, before the scheduler starts. */
maxrtos_status_t maxrtos_buffer_create(
    maxrtos_partition_id_t partition_id,
    size_t max_message_size,
    size_t max_nb_message,
    maxrtos_queuing_discipline_t discipline,
    maxrtos_buffer_id_t * out_id );

/**
 * @brief Send a message for the running process current_id.
 *
 * timeout is in nanoseconds: 0 does not wait. A blocked receiver gets the
 * message directly.
 *
 * @return MAXRTOS_OK if sent. MAXRTOS_ERR_QUEUE_FULL if full and timeout is 0.
 * MAXRTOS_PENDING if blocked: run *out_next_id, or idle if it is
 * MAXRTOS_INVALID_PROCESS_ID. The result is delivered on resume.
 */
maxrtos_status_t maxrtos_kernel_buffer_send(
    maxrtos_buffer_id_t id,
    void const * message,
    size_t message_size,
    maxrtos_time_t timeout,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t current_id,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Receive a message for the running process current_id.
 *
 * buffer_size must be at least the buffer's message size.
 *
 * @return As maxrtos_kernel_buffer_send(), with MAXRTOS_ERR_QUEUE_EMPTY if
 * empty and timeout is 0.
 */
maxrtos_status_t maxrtos_kernel_buffer_receive(
    maxrtos_buffer_id_t id,
    void * out_message,
    size_t buffer_size,
    maxrtos_time_t timeout,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t current_id,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Read a buffer's configuration, fill level and waiter count.
 *
 * The architecture layer must already have validated out_status.
 */
maxrtos_status_t maxrtos_kernel_buffer_get_status(
    maxrtos_buffer_id_t id,
    maxrtos_process_id_t current_id,
    maxrtos_buffer_status_t * out_status );

#endif /* MAXRTOS_KERNEL_BUFFER_H */
