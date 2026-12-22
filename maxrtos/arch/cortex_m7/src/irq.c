/**
 * @file irq.c
 * @brief NVIC side of partition-owned interrupts.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "maxrtos/arch/cortex_m7/irq.h"
#include "maxrtos/arch/cortex_m7/context_switch.h"
#include "maxrtos/arch/cortex_m7/fault_handlers.h"
#include "maxrtos/arch/cortex_m7/port.h"
#include "maxrtos/kernel/assert.h"
#include "maxrtos/kernel/irq.h"
#include "maxrtos/kernel/tick.h"

/* Implemented by every Cortex-M7, whatever its number of priority bits. */
#define MAXRTOS_IRQ_PRIORITY ( 0x80U )

void maxrtos_arch_irq_sync( void )
{
    maxrtos_partition_id_t const slot = maxrtos_kernel_slot_partition();
    size_t const count = maxrtos_kernel_irq_count();
    size_t i;

    for( i = 0U; i < count; i++ )
    {
        maxrtos_irq_t irq = 0U;
        bool enabled = false;

        if( maxrtos_kernel_irq_line( i, slot, &irq, &enabled ) )
        {
            if( enabled )
            {
                MAXRTOS_PORT_NVIC_ENABLE( irq );
            }
            else
            {
                MAXRTOS_PORT_NVIC_DISABLE( irq );
            }
        }
    }

    if( count != 0U )
    {
        MAXRTOS_PORT_BARRIER();
    }
}

void maxrtos_arch_irq_init( void )
{
    size_t const count = maxrtos_kernel_irq_count();
    size_t i;

    for( i = 0U; i < count; i++ )
    {
        maxrtos_irq_t irq = 0U;
        bool enabled = false;

        if( maxrtos_kernel_irq_line(
                i, MAXRTOS_INVALID_PARTITION_ID, &irq, &enabled ) )
        {
            MAXRTOS_PORT_NVIC_DISABLE( irq );
            MAXRTOS_PORT_NVIC_SET_PRIORITY( irq, MAXRTOS_IRQ_PRIORITY );
        }
    }

    /* Otherwise a slot boundary would wait for a partition's handler. */
    if( count != 0U )
    {
        MAXRTOS_PORT_SYSTICK_SET_PRIORITY( MAXRTOS_IRQ_PRIORITY );
    }

    maxrtos_arch_irq_sync();
}

/* A process woken in the current slot preempts a lower-priority one. */
static void maxrtos_arch_irq_preempt(
    maxrtos_partition_table_t * table,
    maxrtos_partition_id_t partition_id )
{
    maxrtos_process_id_t next_id;

    if( ( partition_id == maxrtos_kernel_slot_partition() ) &&
        ( maxrtos_partition_dispatch( table, partition_id, &next_id ) ==
          MAXRTOS_OK ) )
    {
        maxrtos_process_control_block_t * const next_pcb =
            maxrtos_process_get( next_id );

        MAXRTOS_ASSERT( next_pcb != NULL );

        if( next_pcb != maxrtos_arch_get_next_pcb() )
        {
            maxrtos_arch_set_next_pcb( next_pcb );
            maxrtos_arch_request_context_switch();
        }
    }
}

void MaxRTOS_IRQ_Handler( void )
{
    maxrtos_partition_table_t * const table =
        maxrtos_arch_get_partition_table();
    maxrtos_partition_id_t partition_id = MAXRTOS_INVALID_PARTITION_ID;
    uint32_t irq;

    MAXRTOS_PORT_ACTIVE_IRQ( irq );

    /* Also stops a line that nothing owns. A level-triggered device keeps its
     * line pending until the driver serves it. */
    MAXRTOS_PORT_NVIC_DISABLE( irq );
    MAXRTOS_PORT_BARRIER();

    if( ( table != NULL ) && ( maxrtos_kernel_irq_fired(
                                   irq, table, &partition_id ) == MAXRTOS_OK ) )
    {
        maxrtos_arch_irq_preempt( table, partition_id );
    }
}
