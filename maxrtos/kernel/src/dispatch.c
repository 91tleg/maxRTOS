/**
 * @file dispatch.c
 * @brief Process state changes for a scheduling decision.
 *
 * READY processes are in a ready queue. The RUNNING one is not.
 */

#include <stdbool.h>
#include <stddef.h>

#include "maxrtos/kernel/dispatch.h"
#include "maxrtos/kernel/process.h"
#include "maxrtos/kernel/scheduler.h"

/* The RUNNING process, or none: *out_pcb is NULL for MAXRTOS_INVALID_PROCESS_ID
 * and the call still succeeds. */
static maxrtos_status_t maxrtos_dispatch_running(
    maxrtos_process_id_t id,
    maxrtos_process_control_block_t ** out_pcb )
{
    maxrtos_status_t status;

    status = MAXRTOS_OK;
    *out_pcb = NULL;

    if( id != MAXRTOS_INVALID_PROCESS_ID )
    {
        maxrtos_process_control_block_t * pcb;

        pcb = maxrtos_process_get( id );

        if( pcb == NULL )
        {
            status = MAXRTOS_ERR_INVALID_ID;
        }
        else if( pcb->state != MAXRTOS_PROCESS_STATE_RUNNING )
        {
            status = MAXRTOS_ERR_INVALID_STATE;
        }
        else
        {
            *out_pcb = pcb;
        }
    }

    return status;
}

/* Takes the head of the @p priority queue and runs it. The current process,
 * if any, goes back to the head of its own queue: it stays the oldest. If
 * that fails, both processes are put back as they were. */
static maxrtos_status_t maxrtos_dispatch_switch(
    maxrtos_scheduler_context_t * ctx,
    maxrtos_process_control_block_t * current_pcb,
    maxrtos_process_control_block_t * next_pcb,
    uint32_t priority )
{
    maxrtos_status_t status;

    status = MAXRTOS_OK;

    /* A RUNNING process is not in a ready queue. */
    maxrtos_scheduler_pop( ctx, priority );

    if( current_pcb != NULL )
    {
        current_pcb->state = MAXRTOS_PROCESS_STATE_READY;

        status = maxrtos_scheduler_enqueue_front(
            ctx, current_pcb->id, current_pcb->priority );

        if( status != MAXRTOS_OK )
        {
            current_pcb->state = MAXRTOS_PROCESS_STATE_RUNNING;

            ( void ) maxrtos_scheduler_enqueue_front(
                ctx, next_pcb->id, ( uint8_t ) priority );
        }
    }

    if( status == MAXRTOS_OK )
    {
        next_pcb->state = MAXRTOS_PROCESS_STATE_RUNNING;
    }

    return status;
}

maxrtos_status_t maxrtos_kernel_dispatch(
    maxrtos_scheduler_context_t * ctx,
    maxrtos_process_id_t current_id,
    maxrtos_process_id_t * out_next_id )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( ctx != NULL ) && ( out_next_id != NULL ) )
    {
        maxrtos_process_control_block_t * current_pcb;

        status = maxrtos_dispatch_running( current_id, &current_pcb );

        if( status != MAXRTOS_OK )
        {
            /* Bad current process. */
        }
        else if( ctx->ready_mask == 0U )
        {
            /* Nothing to run. Only an initial dispatch needs a process. */
            if( current_pcb != NULL )
            {
                *out_next_id = current_id;
            }
            else
            {
                status = MAXRTOS_ERR_QUEUE_EMPTY;
            }
        }
        else
        {
            /* Priority 0 is the highest, so the lowest set bit wins. */
            uint32_t const priority =
                maxrtos_kernel_lowest_set_bit( ctx->ready_mask );
            maxrtos_process_id_t const next_id =
                maxrtos_scheduler_head( ctx, priority );
            maxrtos_process_control_block_t * const next_pcb =
                maxrtos_process_get( next_id );

            if( next_pcb == NULL )
            {
                status = MAXRTOS_ERR_INVALID_ID;
            }
            else if( next_pcb->state != MAXRTOS_PROCESS_STATE_READY )
            {
                status = MAXRTOS_ERR_INVALID_STATE;
            }
            else if(
                ( current_pcb != NULL ) &&
                ( priority >= current_pcb->priority ) )
            {
                /* Only a higher priority preempts: no time slicing. */
                *out_next_id = current_id;
            }
            else
            {
                status = maxrtos_dispatch_switch(
                    ctx, current_pcb, next_pcb, priority );

                if( status == MAXRTOS_OK )
                {
                    *out_next_id = next_id;
                }
            }
        }
    }

    return status;
}

maxrtos_status_t maxrtos_kernel_block_and_dispatch(
    maxrtos_scheduler_context_t * ctx,
    maxrtos_process_id_t blocking_id,
    maxrtos_process_id_t * out_next_id )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( ctx != NULL ) && ( out_next_id != NULL ) &&
        ( blocking_id != MAXRTOS_INVALID_PROCESS_ID ) )
    {
        maxrtos_process_control_block_t * blocking_pcb;

        blocking_pcb = maxrtos_process_get( blocking_id );

        if( blocking_pcb == NULL )
        {
            status = MAXRTOS_ERR_INVALID_ID;
        }
        else if( blocking_pcb->state != MAXRTOS_PROCESS_STATE_RUNNING )
        {
            status = MAXRTOS_ERR_INVALID_STATE;
        }
        else
        {
            maxrtos_process_id_t next_id;

            status = maxrtos_scheduler_next( ctx, &next_id );

            /* A blocking transition requires another READY process.
             * If the READY queue is empty, leave the blocking process
             * in the RUNNING state and return the scheduler error. */
            if( status == MAXRTOS_OK )
            {
                maxrtos_process_control_block_t * next_pcb;

                next_pcb = maxrtos_process_get( next_id );

                if( next_pcb == NULL )
                {
                    status = MAXRTOS_ERR_INVALID_ID;
                }
                else if( next_pcb->state != MAXRTOS_PROCESS_STATE_READY )
                {
                    status = MAXRTOS_ERR_INVALID_STATE;
                }
                else
                {
                    /* Remove the selected process from the READY queue
                     * before transitioning it to RUNNING. A RUNNING
                     * process shall not be present in the READY queue. */
                    status = maxrtos_scheduler_take_next( ctx, &next_id );

                    if( status == MAXRTOS_OK )
                    {
                        blocking_pcb->state = MAXRTOS_PROCESS_STATE_BLOCKED;
                        next_pcb->state = MAXRTOS_PROCESS_STATE_RUNNING;
                        *out_next_id = next_id;
                    }
                }
            }
        }
    }

    return status;
}
