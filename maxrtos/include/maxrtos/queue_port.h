/**
 * @file queue_port.h
 * @brief Public queue port interface.
 */

#ifndef MAXRTOS_QUEUE_PORT_H
#define MAXRTOS_QUEUE_PORT_H

#include <stddef.h>

#include "maxrtos/status.h"
#include "maxrtos/types.h"
#include "maxrtos/config.h"

/*
 * Ports are named by generated ID (PORT_ID_<name>). A partition the module
 * does not list as sender or receiver gets MAXRTOS_ERR_INVALID_ID. Messages
 * and buffers must be in the caller's partition memory (stacks or globals).
 * A send passes exactly the port's message size; a receive buffer holds at
 * least that.
 */

/**
 * @brief Send a message, waiting while the queue is full.
 *
 * timeout is in nanoseconds: 0 does not wait.
 */
maxrtos_status_t maxrtos_queue_port_send(
    maxrtos_queue_port_id_t id,
    void const * message,
    size_t message_size,
    maxrtos_time_t timeout );

/**
 * @brief Receive a message, waiting while the queue is empty.
 *
 * timeout is in nanoseconds: 0 does not wait.
 */
maxrtos_status_t maxrtos_queue_port_receive(
    maxrtos_queue_port_id_t id,
    void * out_message,
    size_t buffer_size,
    maxrtos_time_t timeout );

/** @brief Queued messages, or 0 if the caller may not use the port. */
size_t maxrtos_queue_port_count( maxrtos_queue_port_id_t id );

#endif /* MAXRTOS_QUEUE_PORT_H */
