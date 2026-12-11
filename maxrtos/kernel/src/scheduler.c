/**
 * @file scheduler.c
 * @brief The ready queues.
 */

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#include "maxrtos/kernel/scheduler.h"
#include "maxrtos/kernel/process.h"
#include "maxrtos/kernel/waitlist.h"

/* Entries after the removed one shift toward the head, keeping the order. */
static maxrtos_status_t maxrtos_scheduler_queue_remove_id(
    maxrtos_ready_queue_t * queue,
    maxrtos_process_id_t id )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_NOT_FOUND;

    if( queue != NULL )
    {
        size_t scan;
        size_t index;
        size_t found_index;
        bool found;

        found_index = 0U;
        found = false;

        for( scan = 0U; ( scan < queue->count ) && ( found == false ); scan++ )
        {
            index = ( queue->head + scan ) % MAXRTOS_MAX_READY_PER_PRIORITY;

            if( queue->items[ index ] == id )
            {
                found = true;
                found_index = scan;
            }
        }

        if( found == true )
        {
            for( scan = found_index; ( scan + 1U ) < queue->count; scan++ )
            {
                index = ( queue->head + scan ) % MAXRTOS_MAX_READY_PER_PRIORITY;

                queue->items[ index ] = queue->items
                                            [ ( queue->head + scan + 1U ) %
                                              MAXRTOS_MAX_READY_PER_PRIORITY ];
            }

            queue->count--;
            status = MAXRTOS_OK;
        }
    }

    return status;
}

maxrtos_status_t maxrtos_scheduler_init( maxrtos_scheduler_context_t * ctx )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ctx != NULL )
    {
        size_t priority;

        for( priority = 0U; priority <= MAXRTOS_MAX_PRIORITY; priority++ )
        {
            ctx->queues[ priority ].head = 0U;
            ctx->queues[ priority ].count = 0U;
        }

        ctx->ready_mask = 0U;

        status = MAXRTOS_OK;
    }

    return status;
}

maxrtos_status_t maxrtos_scheduler_add_process(
    maxrtos_scheduler_context_t * ctx,
    maxrtos_process_id_t id )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ctx != NULL )
    {
        maxrtos_process_control_block_t const * pcb;

        pcb = NULL;
        status = MAXRTOS_ERR_INVALID_ID;

        pcb = maxrtos_process_get( id );

        if( pcb != NULL )
        {
            if( pcb->state != MAXRTOS_PROCESS_STATE_READY )
            {
                status = MAXRTOS_ERR_INVALID_STATE;
            }
            else
            {
                status = maxrtos_scheduler_enqueue( ctx, id, pcb->priority );
            }
        }
    }

    return status;
}

maxrtos_status_t maxrtos_scheduler_remove_process(
    maxrtos_scheduler_context_t * ctx,
    maxrtos_process_id_t id )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ctx != NULL )
    {
        maxrtos_process_control_block_t * pcb;

        pcb = NULL;
        status = MAXRTOS_ERR_INVALID_ID;

        pcb = maxrtos_process_get( id );

        if( pcb != NULL )
        {
            if( pcb->state != MAXRTOS_PROCESS_STATE_READY )
            {
                status = MAXRTOS_ERR_INVALID_STATE;
            }
            else
            {
                status = maxrtos_scheduler_queue_remove_id(
                    &ctx->queues[ pcb->priority ], id );

                if( ctx->queues[ pcb->priority ].count == 0U )
                {
                    ctx->ready_mask &= ~( UINT32_C( 1 ) << pcb->priority );
                }
            }
        }
    }

    return status;
}
