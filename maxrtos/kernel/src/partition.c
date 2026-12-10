/**
 * @file partition.c
 * @brief Partition scheduling and dispatch.
 */

#include <stdbool.h>
#include <stddef.h>

#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/dispatch.h"
#include "maxrtos/kernel/process.h"

maxrtos_status_t maxrtos_partition_table_init(
    maxrtos_partition_table_t * table )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( table != NULL )
    {
        size_t partition_id;

        status = MAXRTOS_OK;

        for( partition_id = 0U; ( partition_id < MAXRTOS_MAX_PARTITIONS ) &&
                                ( status == MAXRTOS_OK );
             partition_id++ )
        {
            status =
                maxrtos_scheduler_init( &table->scheduler_ctx[ partition_id ] );
        }

        if( status == MAXRTOS_OK )
        {
            for( partition_id = 0U; partition_id < MAXRTOS_MAX_PARTITIONS;
                 partition_id++ )
            {
                table->current_id[ partition_id ] = MAXRTOS_INVALID_PROCESS_ID;
                table->halted[ partition_id ] = false;
            }
        }
    }

    return status;
}

maxrtos_status_t maxrtos_partition_add_process(
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t id )
{
    maxrtos_status_t status;
    maxrtos_process_control_block_t * pcb;

    status = MAXRTOS_ERR_INVALID_ARG;
    pcb = NULL;

    if( table != NULL )
    {
        pcb = maxrtos_process_get( id );

        if( pcb == NULL )
        {
            status = MAXRTOS_ERR_INVALID_ID;
        }
        else if( pcb->partition_id >= MAXRTOS_MAX_PARTITIONS )
        {
            status = MAXRTOS_ERR_INVALID_ARG;
        }
        else
        {
            status = maxrtos_scheduler_add_process(
                &table->scheduler_ctx[ pcb->partition_id ], id );
        }
    }

    return status;
}

static maxrtos_status_t maxrtos_partition_select(
    maxrtos_partition_table_t * table,
    maxrtos_partition_id_t partition_id,
    maxrtos_process_id_t * out_next_id,
    bool yield )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( table != NULL ) && ( out_next_id != NULL ) &&
        ( partition_id < MAXRTOS_MAX_PARTITIONS ) )
    {
        if( table->halted[ partition_id ] )
        {
            status = MAXRTOS_ERR_PARTITION_HALTED;
        }
        else
        {
            status = yield ? maxrtos_kernel_dispatch_yield(
                                 &table->scheduler_ctx[ partition_id ],
                                 table->current_id[ partition_id ],
                                 out_next_id )
                           : maxrtos_kernel_dispatch(
                                 &table->scheduler_ctx[ partition_id ],
                                 table->current_id[ partition_id ],
                                 out_next_id );

            if( status == MAXRTOS_OK )
            {
                table->current_id[ partition_id ] = *out_next_id;
            }
        }
    }

    return status;
}

maxrtos_status_t maxrtos_partition_dispatch(
    maxrtos_partition_table_t * table,
    maxrtos_partition_id_t partition_id,
    maxrtos_process_id_t * out_next_id )
{
    return maxrtos_partition_select( table, partition_id, out_next_id, false );
}

maxrtos_status_t maxrtos_partition_yield(
    maxrtos_partition_table_t * table,
    maxrtos_partition_id_t partition_id,
    maxrtos_process_id_t * out_next_id )
{
    return maxrtos_partition_select( table, partition_id, out_next_id, true );
}

maxrtos_status_t maxrtos_partition_ready_process(
    maxrtos_partition_table_t * table,
    maxrtos_partition_id_t partition_id,
    maxrtos_process_id_t id )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( table != NULL ) && ( partition_id < MAXRTOS_MAX_PARTITIONS ) )
    {
        status = maxrtos_process_set_state( id, MAXRTOS_PROCESS_STATE_READY );

        if( status == MAXRTOS_OK )
        {
            status = maxrtos_scheduler_add_process(
                &table->scheduler_ctx[ partition_id ], id );
        }
    }

    return status;
}

maxrtos_status_t maxrtos_partition_block_and_dispatch(
    maxrtos_partition_table_t * table,
    maxrtos_partition_id_t partition_id,
    maxrtos_process_id_t blocking_id,
    maxrtos_process_id_t * out_next_id )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( table != NULL ) && ( out_next_id != NULL ) &&
        ( partition_id < MAXRTOS_MAX_PARTITIONS ) )
    {
        if( table->halted[ partition_id ] )
        {
            status = MAXRTOS_ERR_PARTITION_HALTED;
        }
        else
        {
            status = maxrtos_kernel_block_and_dispatch(
                &table->scheduler_ctx[ partition_id ],
                blocking_id,
                out_next_id );

            if( status == MAXRTOS_ERR_QUEUE_EMPTY )
            {
                /* Nothing else to run: block anyway and let the CPU idle. */
                status = maxrtos_process_set_state(
                    blocking_id, MAXRTOS_PROCESS_STATE_BLOCKED );
                *out_next_id = MAXRTOS_INVALID_PROCESS_ID;
            }

            if( status == MAXRTOS_OK )
            {
                table->current_id[ partition_id ] = *out_next_id;
            }
        }
    }

    return status;
}

maxrtos_status_t maxrtos_partition_set_process_priority(
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t id,
    uint8_t priority )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( table != NULL ) && ( priority <= MAXRTOS_MAX_PRIORITY ) )
    {
        maxrtos_process_control_block_t * pcb;

        pcb = maxrtos_process_get( id );

        if( pcb == NULL )
        {
            status = MAXRTOS_ERR_INVALID_ID;
        }
        else if( pcb->partition_id >= MAXRTOS_MAX_PARTITIONS )
        {
            status = MAXRTOS_ERR_INVALID_ARG;
        }
        else if( pcb->priority == priority )
        {
            /* Keep its place in the queue. */
            status = MAXRTOS_OK;
        }
        else
        {
            maxrtos_scheduler_context_t * ctx;
            uint8_t old_priority;
            bool queued;

            ctx = &table->scheduler_ctx[ pcb->partition_id ];
            old_priority = pcb->priority;

            /* A READY process may not be queued yet. */
            queued =
                ( pcb->state == MAXRTOS_PROCESS_STATE_READY ) &&
                ( maxrtos_scheduler_remove_process( ctx, id ) == MAXRTOS_OK );

            pcb->priority = priority;
            status = MAXRTOS_OK;

            if( queued )
            {
                status = maxrtos_scheduler_add_process( ctx, id );

                if( status != MAXRTOS_OK )
                {
                    /* The slot just freed in the old queue is still
                     * there, so this cannot fail. */
                    pcb->priority = old_priority;
                    ( void ) maxrtos_scheduler_add_process( ctx, id );
                }
            }
        }
    }

    return status;
}
