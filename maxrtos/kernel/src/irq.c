/**
 * @file irq.c
 * @brief Interrupt lines owned by partitions.
 */

#include <stdbool.h>
#include <stddef.h>

#include "maxrtos/config.h"

#include "maxrtos/kernel/irq.h"
#include "maxrtos/kernel/ipc_block.h"
#include "maxrtos/kernel/process.h"
#include "maxrtos/kernel/tick.h"
#include "maxrtos/kernel/waitlist.h"

/* ARMv7-M has at most 240 external interrupts. */
#define MAXRTOS_IRQ_NUMBER_LIMIT ( 240U )

typedef struct
{
    maxrtos_irq_t irq;
    maxrtos_partition_id_t partition_id;
    bool armed;
    bool fired; /* with no process waiting */
    maxrtos_process_id_t last_waiter;
    maxrtos_waitlist_t waiters;
} maxrtos_irq_line_t;

static maxrtos_irq_line_t s_lines[ MAXRTOS_MAX_IRQ_LINES ];
static size_t s_line_count = 0U;

static maxrtos_irq_line_t * maxrtos_irq_get( maxrtos_irq_t irq )
{
    maxrtos_irq_line_t * line = NULL;
    size_t i;

    for( i = 0U; ( i < s_line_count ) && ( line == NULL ); i++ )
    {
        if( s_lines[ i ].irq == irq )
        {
            line = &s_lines[ i ];
        }
    }

    return line;
}

static void maxrtos_irq_clear( maxrtos_irq_line_t * line )
{
    line->armed = false;
    line->fired = false;
    line->last_waiter = MAXRTOS_INVALID_PROCESS_ID;
}

void maxrtos_irq_pool_init( void )
{
    s_line_count = 0U;
}

maxrtos_status_t maxrtos_irq_register(
    maxrtos_irq_t irq,
    maxrtos_partition_id_t partition_id )
{
    maxrtos_status_t status;

    if( ( irq >= MAXRTOS_IRQ_NUMBER_LIMIT ) ||
        ( partition_id >= MAXRTOS_MAX_PARTITIONS ) )
    {
        status = MAXRTOS_ERR_INVALID_ARG;
    }
    else if( maxrtos_irq_get( irq ) != NULL )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else if( s_line_count >= MAXRTOS_MAX_IRQ_LINES )
    {
        status = MAXRTOS_ERR_POOL_FULL;
    }
    else
    {
        maxrtos_irq_line_t * const line = &s_lines[ s_line_count ];

        line->irq = irq;
        line->partition_id = partition_id;
        maxrtos_irq_clear( line );
        ( void ) maxrtos_waitlist_init( &line->waiters );
        s_line_count++;
        status = MAXRTOS_OK;
    }

    return status;
}

maxrtos_status_t maxrtos_kernel_irq_wait(
    maxrtos_irq_t irq,
    maxrtos_time_t timeout,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t current_id,
    maxrtos_process_id_t * out_next_id )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( table != NULL ) && ( out_next_id != NULL ) &&
        ( timeout >= MAXRTOS_TIMEOUT_INFINITE ) )
    {
        maxrtos_irq_line_t * const line = maxrtos_irq_get( irq );
        maxrtos_process_control_block_t const * const pcb =
            maxrtos_process_get( current_id );

        if( ( line == NULL ) || ( pcb == NULL ) ||
            ( line->partition_id != pcb->partition_id ) )
        {
            status = MAXRTOS_ERR_INVALID_ID;
        }
        else if( maxrtos_waitlist_count( &line->waiters ) != 0U )
        {
            status = MAXRTOS_ERR_INVALID_STATE;
        }
        else if( line->fired )
        {
            line->fired = false;
            line->last_waiter = current_id;
            status = MAXRTOS_OK;
        }
        else if( timeout == 0 )
        {
            line->armed = true;
            line->last_waiter = current_id;
            status = MAXRTOS_ERR_TIMEOUT;
        }
        else
        {
            maxrtos_time_t wake_time = MAXRTOS_TIME_NONE;

            status = maxrtos_kernel_time_after( timeout, &wake_time );

            if( status == MAXRTOS_OK )
            {
                maxrtos_ipc_operation_t op;

                op.kind = MAXRTOS_IPC_OP_IRQ_WAIT;

                status = maxrtos_ipc_block_current(
                    table,
                    current_id,
                    &line->waiters,
                    wake_time,
                    &op,
                    out_next_id );

                if( status == MAXRTOS_OK )
                {
                    line->armed = true;
                    line->last_waiter = current_id;
                    status = MAXRTOS_PENDING;
                }
            }
        }
    }

    return status;
}

maxrtos_status_t maxrtos_kernel_irq_fired(
    maxrtos_irq_t irq,
    maxrtos_partition_table_t * table,
    maxrtos_partition_id_t * out_partition_id )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( table != NULL ) && ( out_partition_id != NULL ) )
    {
        maxrtos_irq_line_t * const line = maxrtos_irq_get( irq );

        if( line == NULL )
        {
            status = MAXRTOS_ERR_INVALID_ID;
        }
        else
        {
            maxrtos_process_id_t waiter = MAXRTOS_INVALID_PROCESS_ID;
            maxrtos_ipc_operation_t op;

            line->armed = false;

            if( maxrtos_ipc_wake_one( &line->waiters, &waiter, &op ) !=
                MAXRTOS_OK )
            {
                line->fired = true;
                status = MAXRTOS_ERR_NOT_FOUND;
            }
            else
            {
                status = maxrtos_ipc_resolve( table, waiter, MAXRTOS_OK );

                if( status == MAXRTOS_OK )
                {
                    *out_partition_id = line->partition_id;
                }
            }
        }
    }

    return status;
}

void maxrtos_kernel_irq_release_process( maxrtos_process_id_t id )
{
    size_t i;

    for( i = 0U; i < s_line_count; i++ )
    {
        if( s_lines[ i ].last_waiter == id )
        {
            maxrtos_irq_clear( &s_lines[ i ] );
        }
    }
}

void maxrtos_kernel_irq_release_partition( maxrtos_partition_id_t partition_id )
{
    size_t i;

    for( i = 0U; i < s_line_count; i++ )
    {
        if( s_lines[ i ].partition_id == partition_id )
        {
            maxrtos_irq_clear( &s_lines[ i ] );
        }
    }
}

size_t maxrtos_kernel_irq_count( void )
{
    return s_line_count;
}

bool maxrtos_kernel_irq_line(
    size_t index,
    maxrtos_partition_id_t slot_partition,
    maxrtos_irq_t * out_irq,
    bool * out_enabled )
{
    bool const found = ( index < s_line_count ) && ( out_irq != NULL ) &&
                       ( out_enabled != NULL );

    if( found )
    {
        *out_irq = s_lines[ index ].irq;
        *out_enabled = s_lines[ index ].armed &&
                       ( s_lines[ index ].partition_id == slot_partition );
    }

    return found;
}
