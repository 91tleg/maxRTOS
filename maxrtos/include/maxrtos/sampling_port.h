/**
 * @file sampling_port.h
 * @brief Public sampling port interface.
 */

#ifndef MAXRTOS_SAMPLING_PORT_H
#define MAXRTOS_SAMPLING_PORT_H

#include <stddef.h>

#include "maxrtos/status.h"
#include "maxrtos/types.h"

/*
 * A sampling port holds one message: a write replaces it, a read returns it
 * without removing it, and neither blocks.
 *
 * Ports are named by generated ID (SAMPLING_PORT_ID_<name>). A partition the
 * module does not list as writer or reader gets MAXRTOS_ERR_INVALID_ID.
 * Messages and buffers must be in the caller's partition memory (stacks or
 * globals). A write passes exactly the port's message size; a read buffer
 * holds at least that.
 */

/** @brief Replace the port's message. */
maxrtos_status_t maxrtos_sampling_port_write(
    maxrtos_sampling_port_id_t id,
    void const * message,
    size_t message_size );

/**
 * @brief Read the latest message.
 *
 * @return MAXRTOS_ERR_QUEUE_EMPTY if nothing has been written yet.
 */
maxrtos_status_t maxrtos_sampling_port_read(
    maxrtos_sampling_port_id_t id,
    void * out_message,
    size_t buffer_size );

#endif /* MAXRTOS_SAMPLING_PORT_H */
