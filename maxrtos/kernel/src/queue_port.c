/**
 * @file queue_port.c
 * @brief Implementation of the kernel queuing port interface.
 *
 * Provides bounded FIFO queuing ports and blocking send/receive
 * operations using kernel wait-list and partition scheduling services.
 *
 * This module contains no architecture-specific code.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "maxrtos/kernel/queue_port.h"
#include "maxrtos/kernel/tick.h"
#include "maxrtos/kernel/ipc_block.h"
#include "maxrtos/kernel/process.h"

typedef struct
{
    bool in_use;
    uint32_t sender_mask;
    uint32_t receiver_mask;

    maxrtos_kernel_fifo_t fifo;

    maxrtos_waitlist_t waiting_receivers;
    maxrtos_waitlist_t waiting_senders;
} maxrtos_queue_port_t;

static maxrtos_queue_port_t s_port_pool[ MAXRTOS_MAX_QUEUE_PORTS ];

/* The partition bits of a mask must name partitions that exist. */
#define MAXRTOS_PARTITION_MASK_VALID( mask_ )                                  \
    ( ( ( mask_ ) >> MAXRTOS_MAX_PARTITIONS ) == 0U )

_Static_assert(
    MAXRTOS_MAX_PARTITIONS < 32U,
    "a partition set is one bit per partition in 32 bits" );

void maxrtos_queue_port_pool_init( void )
{
    size_t i;

    for( i = 0U; i < MAXRTOS_MAX_QUEUE_PORTS; i++ )
    {
        s_port_pool[ i ].in_use = false;
        s_port_pool[ i ].sender_mask = 0U;
        s_port_pool[ i ].receiver_mask = 0U;
        ( void ) maxrtos_waitlist_init( &s_port_pool[ i ].waiting_receivers );
        ( void ) maxrtos_waitlist_init( &s_port_pool[ i ].waiting_senders );
    }
}

/* The port, if it exists and the process's partition is in @p mask of it
 * (the sender or the receiver set, or both for a count). */
static maxrtos_queue_port_t * maxrtos_queue_port_for_process(
    maxrtos_queue_port_id_t id,
    maxrtos_process_id_t process_id,
    bool sending,
    bool receiving )
{
    maxrtos_queue_port_t * port;
    maxrtos_process_control_block_t const * pcb;

    port = NULL;
    pcb = maxrtos_process_get( process_id );

    if( ( pcb != NULL ) && ( pcb->partition_id < MAXRTOS_MAX_PARTITIONS ) &&
        ( id < ( maxrtos_queue_port_id_t ) MAXRTOS_MAX_QUEUE_PORTS ) &&
        ( s_port_pool[ id ].in_use == true ) )
    {
        uint32_t allowed;

        allowed = 0U;

        if( sending )
        {
            allowed |= s_port_pool[ id ].sender_mask;
        }

        if( receiving )
        {
            allowed |= s_port_pool[ id ].receiver_mask;
        }

        if( ( allowed & ( UINT32_C( 1 ) << pcb->partition_id ) ) != 0U )
        {
            port = &s_port_pool[ id ];
        }
    }

    return port;
}

maxrtos_status_t maxrtos_queue_port_create(
    void * storage,
    size_t storage_size,
    size_t message_size,
    size_t capacity,
    uint32_t sender_mask,
    uint32_t receiver_mask,
    maxrtos_queue_port_id_t * out_id )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( storage != NULL ) && ( out_id != NULL ) && ( sender_mask != 0U ) &&
        ( receiver_mask != 0U ) &&
        MAXRTOS_PARTITION_MASK_VALID( sender_mask ) &&
        MAXRTOS_PARTITION_MASK_VALID( receiver_mask ) )
    {
        size_t i;

        status = MAXRTOS_ERR_POOL_FULL;

        for( i = 0U;
             ( i < MAXRTOS_MAX_QUEUE_PORTS ) && ( status != MAXRTOS_OK ) &&
             ( status != MAXRTOS_ERR_INVALID_ARG );
             i++ )
        {
            if( s_port_pool[ i ].in_use == false )
            {
                status = maxrtos_kernel_fifo_init(
                    &s_port_pool[ i ].fifo,
                    storage,
                    storage_size,
                    message_size,
                    capacity );

                if( status == MAXRTOS_OK )
                {
                    s_port_pool[ i ].in_use = true;
                    s_port_pool[ i ].sender_mask = sender_mask;
                    s_port_pool[ i ].receiver_mask = receiver_mask;
                    ( void ) maxrtos_waitlist_init(
                        &s_port_pool[ i ].waiting_receivers );
                    ( void ) maxrtos_waitlist_init(
                        &s_port_pool[ i ].waiting_senders );

                    *out_id = ( maxrtos_queue_port_id_t ) i;
                }
            }
        }
    }

    return status;
}

size_t maxrtos_kernel_queue_port_count(
    maxrtos_queue_port_id_t id,
    maxrtos_process_id_t current_id )
{
    size_t count;
    maxrtos_queue_port_t const * port;

    count = 0U;
    port = maxrtos_queue_port_for_process( id, current_id, true, true );

    if( port != NULL )
    {
        count = maxrtos_kernel_fifo_count( &port->fifo );
    }

    return count;
}

maxrtos_status_t maxrtos_kernel_queue_port_get_status(
    maxrtos_queue_port_id_t id,
    maxrtos_process_id_t current_id,
    maxrtos_queue_port_status_t * out_status )
{
    maxrtos_status_t status;
    maxrtos_queue_port_t const * port;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( out_status != NULL )
    {
        port = maxrtos_queue_port_for_process( id, current_id, true, true );

        if( port == NULL )
        {
            status = MAXRTOS_ERR_INVALID_ID;
        }
        else
        {
            out_status->message_size = port->fifo.message_size;
            out_status->capacity = port->fifo.capacity;
            out_status->nb_message = maxrtos_kernel_fifo_count( &port->fifo );
            out_status->waiting_receivers =
                maxrtos_waitlist_count( &port->waiting_receivers );
            out_status->waiting_senders =
                maxrtos_waitlist_count( &port->waiting_senders );
            status = MAXRTOS_OK;
        }
    }

    return status;
}

maxrtos_status_t maxrtos_kernel_queue_port_send(
    maxrtos_queue_port_id_t id,
    void const * message,
    size_t message_size,
    maxrtos_time_t timeout,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t current_id,
    maxrtos_process_id_t * out_next_id )
{
    maxrtos_status_t status;

    maxrtos_queue_port_t * port;

    port = NULL;
    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( message != NULL ) && ( table != NULL ) && ( out_next_id != NULL ) &&
        ( timeout >= MAXRTOS_TIMEOUT_INFINITE ) )
    {
        port = maxrtos_queue_port_for_process( id, current_id, true, false );

        if( port == NULL )
        {
            status = MAXRTOS_ERR_INVALID_ID;
        }
    }

    if( ( port != NULL ) && ( message_size == port->fifo.message_size ) )
    {
        maxrtos_process_id_t receiver_id;
        maxrtos_ipc_operation_t receiver_op;

        if( maxrtos_ipc_wake_one(
                &port->waiting_receivers, &receiver_id, &receiver_op ) ==
            MAXRTOS_OK )
        {
            /* A receiver only blocks on an empty queue, so the message
             * goes straight to it. Copying here keeps FIFO order and
             * means the receiver needs no second call. */
            if( ( receiver_op.kind == MAXRTOS_IPC_OP_QUEUE_RECEIVE ) &&
                ( receiver_op.payload.queue_receive.buffer_size >=
                  message_size ) )
            {
                ( void ) memcpy(
                    receiver_op.payload.queue_receive.out_message,
                    message,
                    message_size );

                status = maxrtos_ipc_resolve( table, receiver_id, MAXRTOS_OK );
            }
            else
            {
                /* Not a usable receiver. Resume it with an error and keep
                 * the message queued. */
                ( void ) maxrtos_ipc_resolve(
                    table, receiver_id, MAXRTOS_ERR_INVALID_STATE );

                status = maxrtos_kernel_fifo_push(
                    &port->fifo, message, message_size );
            }
        }
        else
        {
            status =
                maxrtos_kernel_fifo_push( &port->fifo, message, message_size );
        }

        if( ( status == MAXRTOS_ERR_QUEUE_FULL ) && ( timeout != 0 ) )
        {
            maxrtos_time_t wake_time;

            wake_time = MAXRTOS_TIME_NONE;
            status = maxrtos_kernel_time_after( timeout, &wake_time );

            if( status == MAXRTOS_OK )
            {
                maxrtos_ipc_operation_t op;

                op.kind = MAXRTOS_IPC_OP_QUEUE_SEND;
                op.payload.queue_send.message = message;
                op.payload.queue_send.message_size = message_size;

                status = maxrtos_ipc_block_current(
                    table,
                    current_id,
                    &port->waiting_senders,
                    wake_time,
                    &op,
                    out_next_id );

                if( status == MAXRTOS_OK )
                {
                    status = MAXRTOS_PENDING;
                }
                else if( status == MAXRTOS_ERR_QUEUE_EMPTY )
                {
                    /* No other process in the partition to run, so the
                     * caller cannot be blocked: report the queue state
                     * as a non-blocking send would. */
                    status = MAXRTOS_ERR_QUEUE_FULL;
                }
                else
                {
                    /* Any other status is returned as is. */
                }
            }
        }
    }

    return status;
}

maxrtos_status_t maxrtos_kernel_queue_port_receive(
    maxrtos_queue_port_id_t id,
    void * out_message,
    size_t buffer_size,
    maxrtos_time_t timeout,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t current_id,
    maxrtos_process_id_t * out_next_id )
{
    maxrtos_status_t status;

    maxrtos_queue_port_t * port;

    port = NULL;
    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( out_message != NULL ) && ( table != NULL ) &&
        ( out_next_id != NULL ) && ( timeout >= MAXRTOS_TIMEOUT_INFINITE ) )
    {
        port = maxrtos_queue_port_for_process( id, current_id, false, true );

        if( port == NULL )
        {
            status = MAXRTOS_ERR_INVALID_ID;
        }
    }

    if( port != NULL )
    {
        status =
            maxrtos_kernel_fifo_pop( &port->fifo, out_message, buffer_size );

        if( status == MAXRTOS_OK )
        {
            maxrtos_process_id_t sender_id;
            maxrtos_ipc_operation_t sender_op;

            /* A slot just freed: admit one blocked sender. */
            if( maxrtos_ipc_wake_one(
                    &port->waiting_senders, &sender_id, &sender_op ) ==
                MAXRTOS_OK )
            {
                maxrtos_status_t sender_result;

                sender_result = MAXRTOS_ERR_INVALID_STATE;

                if( sender_op.kind == MAXRTOS_IPC_OP_QUEUE_SEND )
                {
                    sender_result = maxrtos_kernel_fifo_push(
                        &port->fifo,
                        sender_op.payload.queue_send.message,
                        sender_op.payload.queue_send.message_size );
                }

                ( void ) maxrtos_ipc_resolve( table, sender_id, sender_result );
            }
        }
        else if( ( status == MAXRTOS_ERR_QUEUE_EMPTY ) && ( timeout != 0 ) )
        {
            maxrtos_time_t wake_time;

            wake_time = MAXRTOS_TIME_NONE;
            status = maxrtos_kernel_time_after( timeout, &wake_time );

            if( status == MAXRTOS_OK )
            {
                maxrtos_ipc_operation_t op;

                op.kind = MAXRTOS_IPC_OP_QUEUE_RECEIVE;
                op.payload.queue_receive.out_message = out_message;
                op.payload.queue_receive.buffer_size = buffer_size;

                status = maxrtos_ipc_block_current(
                    table,
                    current_id,
                    &port->waiting_receivers,
                    wake_time,
                    &op,
                    out_next_id );

                if( status == MAXRTOS_OK )
                {
                    status = MAXRTOS_PENDING;
                }
                else
                {
                    /* No other process in the partition to run (or the call
                     * was rejected): return the status as a non-blocking
                     * receive would. */
                }
            }
        }
        else
        {
            /* Non-blocking receive, or an error: return the status. */
        }
    }

    return status;
}
