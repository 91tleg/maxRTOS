/**
 * @file scheduler.h
 * @brief Ready queues, one per priority.
 *
 * A lower number is a higher priority, and equal priorities run in the order
 * they were queued. This only orders READY processes. The dispatch layer
 * decides when the running one gives way.
 */

#ifndef MAXRTOS_KERNEL_SCHEDULER_H
#define MAXRTOS_KERNEL_SCHEDULER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "maxrtos/status.h"
#include "maxrtos/config.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/waitlist.h"

/** @brief The READY processes of one priority, oldest first. */
typedef struct
{
    maxrtos_process_id_t items[ MAXRTOS_MAX_READY_PER_PRIORITY ];
    size_t head;
    size_t count;
} maxrtos_ready_queue_t;

/** @brief The ready queues of one partition. Process storage is not owned. */
typedef struct maxrtos_scheduler_context_s
{
    maxrtos_ready_queue_t queues[ MAXRTOS_MAX_PRIORITY + 1U ];

    /* Bit p is set while queues[ p ] is not empty. */
    uint32_t ready_mask;
} maxrtos_scheduler_context_t;

/**
 * @brief Empty every ready queue.
 *
 * @return MAXRTOS_OK, or MAXRTOS_ERR_INVALID_ARG if ctx is NULL.
 */
maxrtos_status_t maxrtos_scheduler_init( maxrtos_scheduler_context_t * ctx );

/**
 * @brief Queue a READY process at the tail of its priority's queue.
 *
 * The process state is not changed.
 *
 * @return
 *     MAXRTOS_OK on success.
 *     MAXRTOS_ERR_INVALID_ARG if ctx is NULL.
 *     MAXRTOS_ERR_INVALID_ID if id is not an allocated process.
 *     MAXRTOS_ERR_INVALID_STATE if it is not READY.
 *     MAXRTOS_ERR_QUEUE_FULL if the queue is full.
 */
maxrtos_status_t maxrtos_scheduler_add_process(
    maxrtos_scheduler_context_t * ctx,
    maxrtos_process_id_t id );

/**
 * @brief Take a READY process out of its queue, keeping the order of the rest.
 *
 * The process state is not changed.
 *
 * @return
 *     MAXRTOS_OK on success.
 *     MAXRTOS_ERR_INVALID_ARG if ctx is NULL.
 *     MAXRTOS_ERR_INVALID_ID if id is not an allocated process.
 *     MAXRTOS_ERR_INVALID_STATE if it is not READY.
 *     MAXRTOS_ERR_NOT_FOUND if it is not queued.
 */
maxrtos_status_t maxrtos_scheduler_remove_process(
    maxrtos_scheduler_context_t * ctx,
    maxrtos_process_id_t id );

/* The operations below are inline because the dispatcher uses them on every
 * context switch. */

_Static_assert(
    MAXRTOS_MAX_PRIORITY < 32U,
    "the ready mask holds one bit per priority in 32 bits" );

/* Index of the lowest set bit of a non-zero mask, by de Bruijn
 * multiplication: the product's top five bits identify the isolated bit. */
static inline uint32_t maxrtos_scheduler_lowest_set_bit( uint32_t mask )
{
    static const uint8_t s_bit_index[ 32 ] = {
        0U,  1U,  28U, 2U,  29U, 14U, 24U, 3U,  30U, 22U, 20U,
        15U, 25U, 17U, 4U,  8U,  31U, 27U, 13U, 23U, 21U, 19U,
        16U, 7U,  26U, 12U, 18U, 6U,  11U, 5U,  10U, 9U };

    uint32_t isolated;

    isolated = mask & ( ~mask + 1U );

    return s_bit_index[ ( isolated * UINT32_C( 0x077CB531 ) ) >> 27U ];
}

static inline size_t maxrtos_scheduler_queue_tail(
    maxrtos_ready_queue_t const * queue )
{
    size_t tail;

    tail = ( queue->head + queue->count ) % MAXRTOS_MAX_READY_PER_PRIORITY;

    return tail;
}

static inline maxrtos_status_t maxrtos_scheduler_queue_push(
    maxrtos_ready_queue_t * queue,
    maxrtos_process_id_t id )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_QUEUE_FULL;

    if( queue != NULL )
    {
        if( queue->count < MAXRTOS_MAX_READY_PER_PRIORITY )
        {
            size_t tail;

            tail = maxrtos_scheduler_queue_tail( queue );

            queue->items[ tail ] = id;
            queue->count++;
            status = MAXRTOS_OK;
        }
    }

    return status;
}

/* The process at the head of the queue for @p priority, which must not be
 * empty. */
static inline maxrtos_process_id_t maxrtos_scheduler_head(
    maxrtos_scheduler_context_t const * ctx,
    uint32_t priority )
{
    return ctx->queues[ priority ].items[ ctx->queues[ priority ].head ];
}

/**
 * @brief Peek at the process that would run next: the oldest of the highest
 *        priority. Nothing is changed.
 *
 * @return
 *     MAXRTOS_OK on success.
 *     MAXRTOS_ERR_INVALID_ARG if ctx or out_id is NULL.
 *     MAXRTOS_ERR_QUEUE_EMPTY if nothing is READY.
 */
static inline maxrtos_status_t maxrtos_scheduler_next(
    maxrtos_scheduler_context_t const * ctx,
    maxrtos_process_id_t * out_id )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( ctx != NULL ) && ( out_id != NULL ) )
    {
        if( ctx->ready_mask == 0U )
        {
            status = MAXRTOS_ERR_QUEUE_EMPTY;
        }
        else
        {
            /* Priority 0 is the highest, so the lowest set bit wins. */
            uint32_t priority;

            priority = maxrtos_scheduler_lowest_set_bit( ctx->ready_mask );

            *out_id = maxrtos_scheduler_head( ctx, priority );

            status = MAXRTOS_OK;
        }
    }

    return status;
}

/* Remove the head of the non-empty queue for @p priority. */
static inline void maxrtos_scheduler_pop(
    maxrtos_scheduler_context_t * ctx,
    uint32_t priority )
{
    maxrtos_ready_queue_t * queue;

    queue = &ctx->queues[ priority ];
    queue->head = ( queue->head + 1U ) % MAXRTOS_MAX_READY_PER_PRIORITY;
    queue->count--;

    if( queue->count == 0U )
    {
        ctx->ready_mask &= ~( UINT32_C( 1 ) << priority );
    }
}

/**
 * @brief Remove and return the process maxrtos_scheduler_next() would pick,
 *        without looking it up or checking its state.
 *
 * @return MAXRTOS_OK, MAXRTOS_ERR_QUEUE_EMPTY, or MAXRTOS_ERR_INVALID_ARG.
 */
static inline maxrtos_status_t maxrtos_scheduler_take_next(
    maxrtos_scheduler_context_t * ctx,
    maxrtos_process_id_t * out_id )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( ctx != NULL ) && ( out_id != NULL ) )
    {
        if( ctx->ready_mask == 0U )
        {
            status = MAXRTOS_ERR_QUEUE_EMPTY;
        }
        else
        {
            uint32_t priority;

            priority = maxrtos_scheduler_lowest_set_bit( ctx->ready_mask );

            *out_id = maxrtos_scheduler_head( ctx, priority );
            maxrtos_scheduler_pop( ctx, priority );

            status = MAXRTOS_OK;
        }
    }

    return status;
}

/**
 * @brief Queue a process at the tail for @p priority, without looking it up
 *        or checking its state.
 *
 * @return MAXRTOS_OK, MAXRTOS_ERR_QUEUE_FULL, or MAXRTOS_ERR_INVALID_ARG.
 */
static inline maxrtos_status_t maxrtos_scheduler_enqueue(
    maxrtos_scheduler_context_t * ctx,
    maxrtos_process_id_t id,
    uint8_t priority )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( ctx != NULL ) && ( priority <= MAXRTOS_MAX_PRIORITY ) )
    {
        status = maxrtos_scheduler_queue_push( &ctx->queues[ priority ], id );

        if( status == MAXRTOS_OK )
        {
            ctx->ready_mask |= UINT32_C( 1 ) << priority;
        }
    }

    return status;
}

/**
 * @brief Like maxrtos_scheduler_enqueue(), but at the head. For a preempted
 *        process, which runs again before its equal-priority peers.
 */
static inline maxrtos_status_t maxrtos_scheduler_enqueue_front(
    maxrtos_scheduler_context_t * ctx,
    maxrtos_process_id_t id,
    uint8_t priority )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( ctx != NULL ) && ( priority <= MAXRTOS_MAX_PRIORITY ) )
    {
        maxrtos_ready_queue_t * queue;

        queue = &ctx->queues[ priority ];
        status = MAXRTOS_ERR_QUEUE_FULL;

        if( queue->count < MAXRTOS_MAX_READY_PER_PRIORITY )
        {
            queue->head =
                ( queue->head + MAXRTOS_MAX_READY_PER_PRIORITY - 1U ) %
                MAXRTOS_MAX_READY_PER_PRIORITY;
            queue->items[ queue->head ] = id;
            queue->count++;
            ctx->ready_mask |= UINT32_C( 1 ) << priority;
            status = MAXRTOS_OK;
        }
    }

    return status;
}

/** @brief True if a READY process outranks @p priority (a lower number). */
static inline bool maxrtos_scheduler_has_higher(
    maxrtos_scheduler_context_t const * ctx,
    uint8_t priority )
{
    return ( ctx != NULL ) &&
           ( ( ctx->ready_mask & ( ( UINT32_C( 1 ) << priority ) - 1U ) ) !=
             0U );
}

#endif /* MAXRTOS_KERNEL_SCHEDULER_H */
