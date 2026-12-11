/**
 * @file yield.c
 * @brief Voluntary yield.
 *
 * On every context switch path, so it works on the ready queues directly
 * rather than going through the dispatcher.
 */

#include <stddef.h>

#include "maxrtos/kernel/yield.h"
#include "maxrtos/kernel/scheduler.h"

/* Out of line, to keep the common case short. */
__attribute__( ( noinline ) ) static void yield_to_higher(
    maxrtos_scheduler_context_t * ctx,
    uint32_t priority,
    maxrtos_process_control_block_t const * current )
{
    maxrtos_scheduler_pop( ctx, priority );

    /* Cannot fail: a running process has room in its queue. */
    ( void ) maxrtos_scheduler_enqueue( ctx, current->id, current->priority );
}

maxrtos_process_control_block_t * maxrtos_kernel_yield(
    maxrtos_partition_table_t * table,
    maxrtos_process_control_block_t * current )
{
    maxrtos_process_control_block_t * next = NULL;

    if( ( current->state == MAXRTOS_PROCESS_STATE_RUNNING ) &&
        !table->halted[ current->partition_id ] )
    {
        maxrtos_scheduler_context_t * const ctx =
            &table->scheduler_ctx[ current->partition_id ];

        if( ctx->ready_mask != 0U )
        {
            uint32_t const best =
                maxrtos_scheduler_lowest_set_bit( ctx->ready_mask );
            maxrtos_ready_queue_t * const queue = &ctx->queues[ best ];
            maxrtos_process_id_t const id = queue->items[ queue->head ];
            maxrtos_process_control_block_t * const candidate =
                maxrtos_process_get( id );

            if( ( best <= current->priority ) && ( candidate != NULL ) &&
                ( candidate->state == MAXRTOS_PROCESS_STATE_READY ) )
            {
                if( best == current->priority )
                {
                    /* Peers taking turns: the queue keeps its length. */
                    queue->items[ maxrtos_scheduler_queue_tail( queue ) ] =
                        current->id;
                    queue->head =
                        ( queue->head + 1U ) % MAXRTOS_MAX_READY_PER_PRIORITY;
                }
                else
                {
                    yield_to_higher( ctx, best, current );
                }

                current->state = MAXRTOS_PROCESS_STATE_READY;
                candidate->state = MAXRTOS_PROCESS_STATE_RUNNING;
                table->current_id[ current->partition_id ] = id;
                next = candidate;
            }
        }
    }

    return next;
}
