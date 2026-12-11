/**
 * @file sampling_port.h
 * @brief Kernel interface for fixed-size sampling ports.
 *
 * Ports are kernel memory, named by ID. Every call checks the caller's
 * partition against the port's writers or readers.
 */

#ifndef MAXRTOS_KERNEL_SAMPLING_PORT_H
#define MAXRTOS_KERNEL_SAMPLING_PORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "maxrtos/config.h"
#include "maxrtos/sampling_port.h"
#include "maxrtos/status.h"
#include "maxrtos/types.h"

/** @brief Release every port. */
void maxrtos_sampling_port_pool_init( void );

/**
 * @brief Create a sampling port.
 *
 * @p storage must be kernel memory that outlives the port, and at least
 * @p message_size bytes. The masks have bit n set for partition n, and
 * neither may be empty.
 *
 * @return
 *     MAXRTOS_OK on success.
 *     MAXRTOS_ERR_INVALID_ARG for a bad argument, an empty mask, a mask
 *     naming a partition that does not exist, or storage too small.
 *     MAXRTOS_ERR_POOL_FULL if MAXRTOS_MAX_SAMPLING_PORTS ports exist.
 */
maxrtos_status_t maxrtos_sampling_port_create(
    void * storage,
    size_t storage_size,
    size_t message_size,
    uint32_t writer_mask,
    uint32_t reader_mask,
    maxrtos_sampling_port_id_t * out_id );

/**
 * @brief Write a message, replacing the one held.
 *
 * @return
 *     MAXRTOS_OK on success.
 *     MAXRTOS_ERR_INVALID_ID if id names no port, or the process's partition
 *     is not a writer.
 *     MAXRTOS_ERR_INVALID_ARG if message is NULL or message_size is not the
 *     port's message size.
 */
maxrtos_status_t maxrtos_kernel_sampling_port_write(
    maxrtos_sampling_port_id_t id,
    void const * message,
    size_t message_size,
    maxrtos_process_id_t current_id );

/**
 * @brief Read the message held.
 *
 * @return
 *     MAXRTOS_OK on success.
 *     MAXRTOS_ERR_INVALID_ID if id names no port, or the process's partition
 *     is not a reader.
 *     MAXRTOS_ERR_INVALID_ARG if out_message is NULL or buffer_size is
 *     smaller than the message.
 *     MAXRTOS_ERR_QUEUE_EMPTY if nothing has been written.
 */
maxrtos_status_t maxrtos_kernel_sampling_port_read(
    maxrtos_sampling_port_id_t id,
    void * out_message,
    size_t buffer_size,
    maxrtos_process_id_t current_id );

#endif /* MAXRTOS_KERNEL_SAMPLING_PORT_H */
