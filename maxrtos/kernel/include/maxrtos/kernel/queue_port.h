/**
 * @file queue_port.h
 * @brief Kernel interface for fixed-size queuing ports.
 *
 * Ports are kernel memory, named by ID. Every call checks the caller's
 * partition against the port's senders or receivers.
 */

#ifndef MAXRTOS_KERNEL_QUEUE_PORT_H
#define MAXRTOS_KERNEL_QUEUE_PORT_H

#include <stddef.h>
#include <stdint.h>

#include "maxrtos/status.h"
#include "maxrtos/queue_port.h"
#include "maxrtos/config.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/fifo.h"
#include "maxrtos/kernel/waitlist.h"
#include "maxrtos/kernel/scheduler.h"
#include "maxrtos/kernel/partition.h"

typedef struct
{
    size_t message_size;
    size_t capacity;
    size_t nb_message;
    size_t waiting_receivers;
    size_t waiting_senders;
} maxrtos_queue_port_status_t;

/** @brief Release every port. */
void maxrtos_queue_port_pool_init( void );

/**
 * @brief Create a port.
 *
 * storage must be kernel memory of at least message_size * capacity bytes. In
 * the masks, bit n stands for partition n.
 */
maxrtos_status_t maxrtos_queue_port_create(
    void * storage,
    size_t storage_size,
    size_t message_size,
    size_t capacity,
    uint32_t sender_mask,
    uint32_t receiver_mask,
    maxrtos_queue_port_id_t * out_id );

/**
 * @brief Send a message for the running process current_id.
 *
 * timeout is in nanoseconds: 0 does not wait. A blocked receiver, in any
 * partition, gets the message directly.
 *
 * @return MAXRTOS_OK if sent. MAXRTOS_ERR_QUEUE_FULL if full and timeout is 0.
 * MAXRTOS_PENDING if blocked: run *out_next_id, or idle if it is
 * MAXRTOS_INVALID_PROCESS_ID. The result is delivered on resume.
 */
maxrtos_status_t maxrtos_kernel_queue_port_send(
    maxrtos_queue_port_id_t id,
    void const * message,
    size_t message_size,
    maxrtos_time_t timeout,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t current_id,
    maxrtos_process_id_t * out_next_id );

/**
 * @brief Receive a message for the running process current_id.
 *
 * @return As maxrtos_kernel_queue_port_send(), with MAXRTOS_ERR_QUEUE_EMPTY if
 * empty and timeout is 0.
 */
maxrtos_status_t maxrtos_kernel_queue_port_receive(
    maxrtos_queue_port_id_t id,
    void * out_message,
    size_t buffer_size,
    maxrtos_time_t timeout,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t current_id,
    maxrtos_process_id_t * out_next_id );

/** @brief Queued messages, or 0 if the caller may not use the port. */
size_t maxrtos_kernel_queue_port_count(
    maxrtos_queue_port_id_t id,
    maxrtos_process_id_t current_id );

/** @brief Read the state of a port the caller may use. */
maxrtos_status_t maxrtos_kernel_queue_port_get_status(
    maxrtos_queue_port_id_t id,
    maxrtos_process_id_t current_id,
    maxrtos_queue_port_status_t * out_status );

#endif /* MAXRTOS_KERNEL_QUEUE_PORT_H */
