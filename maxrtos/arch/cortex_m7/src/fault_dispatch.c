/**
 * @file fault_dispatch.c
 * @brief Carries out the recovery action for a fault.
 */

#include <stddef.h>
#include <stdint.h>

#include "maxrtos/arch/cortex_m7/fault_handlers.h"
#include "maxrtos/arch/cortex_m7/idle.h"
#include "maxrtos/arch/cortex_m7/irq.h"
#include "maxrtos/arch/cortex_m7/context_switch.h"
#include "maxrtos/arch/cortex_m7/port.h"
#include "maxrtos/kernel/fault_recovery.h"

static maxrtos_health_monitor_t const * s_hm = NULL;
static maxrtos_partition_table_t * s_table = NULL;

__attribute__( ( weak ) ) void maxrtos_arch_fatal( void )
{
    MAXRTOS_PORT_HALT();
}

void maxrtos_arch_set_health_monitor( maxrtos_health_monitor_t const * hm )
{
    s_hm = hm;
}

void maxrtos_arch_set_partition_table( maxrtos_partition_table_t * table )
{
    s_table = table;
}

maxrtos_partition_table_t * maxrtos_arch_get_partition_table( void )
{
    return s_table;
}

void maxrtos_arch_handle_process_fault(
    maxrtos_process_control_block_t * faulting_pcb,
    maxrtos_fault_type_t fault_type )
{
    maxrtos_hm_action_t action;
    maxrtos_status_t status;
    maxrtos_process_control_block_t * current_pcb;

    if( ( s_hm == NULL ) || ( s_table == NULL ) || ( faulting_pcb == NULL ) )
    {
        maxrtos_arch_fatal();
    }

    current_pcb = maxrtos_arch_get_current_pcb();

    status = maxrtos_fault_recovery_handle(
        s_hm,
        s_table,
        /* cppcheck-suppress nullPointerRedundantCheck */
        faulting_pcb->id,
        fault_type,
        &action );

    if( status != MAXRTOS_OK )
    {
        maxrtos_arch_fatal();
    }

    /* Recovery may have disarmed lines. */
    maxrtos_arch_irq_sync();

    switch( action )
    {
        case MAXRTOS_HM_ACTION_IGNORE:
        {
            /* Returning retries the faulting instruction. */
            break;
        }

        case MAXRTOS_HM_ACTION_RESTART_PROCESS:
        {
            status = maxrtos_arch_init_stack( faulting_pcb );

            if( status != MAXRTOS_OK )
            {
                maxrtos_arch_fatal();
            }

            if( faulting_pcb == current_pcb )
            {
                maxrtos_process_id_t next_id;

                /* Requeued behind its peers, so they go first. */
                status = maxrtos_partition_dispatch(
                    s_table, faulting_pcb->partition_id, &next_id );

                if( status == MAXRTOS_ERR_QUEUE_EMPTY )
                {
                    /* It is waiting for its release, and nothing else is
                     * ready. */
                    maxrtos_arch_idle_enter_discarding_current();
                }
                else
                {
                    maxrtos_process_control_block_t * next_pcb;

                    if( status != MAXRTOS_OK )
                    {
                        maxrtos_arch_fatal();
                    }

                    next_pcb = maxrtos_process_get( next_id );

                    if( next_pcb == NULL )
                    {
                        maxrtos_arch_fatal();
                    }

                    /* Clear current so PendSV does not save over the fresh
                     * frame. */
                    maxrtos_arch_set_current_pcb( NULL );
                    maxrtos_arch_set_next_pcb( next_pcb );
                    maxrtos_arch_request_context_switch();
                }
            }
            else
            {
                /* Not running: nothing to switch. */
            }

            break;
        }

        case MAXRTOS_HM_ACTION_HALT_PARTITION:
        {
            /* The halted process must not resume: idle until the next slot. */
            if( ( current_pcb != NULL ) &&
                ( current_pcb->partition_id == faulting_pcb->partition_id ) )
            {
                maxrtos_arch_idle_enter_discarding_current();
            }

            break;
        }

        default:
        {
            maxrtos_arch_fatal();
            break;
        }
    }
}

void maxrtos_arch_handle_fault( maxrtos_fault_type_t fault_type )
{
    maxrtos_arch_handle_process_fault(
        maxrtos_arch_get_current_pcb(), fault_type );
}

void maxrtos_arch_context_invalid( void )
{
    maxrtos_process_control_block_t * const pcb =
        maxrtos_arch_get_current_pcb();
    maxrtos_process_control_block_t * const planned =
        maxrtos_arch_get_next_pcb();

    /* The stack pointer left the stack, or the FPU state was dropped.
     * Handled as a memory fault. */
    if( pcb != NULL )
    {
        maxrtos_arch_handle_process_fault( pcb, MAXRTOS_FAULT_MEMORY_ACCESS );
    }

    if( maxrtos_arch_get_current_pcb() != NULL )
    {
        /* There is no valid context to resume. */
        maxrtos_arch_fatal();
    }

    /* If PendSV was switching partitions, still do that, so the faulting
     * partition cannot take the next one's time. */
    if( ( pcb != NULL ) && ( planned != NULL ) &&
        ( planned->partition_id != pcb->partition_id ) )
    {
        maxrtos_arch_set_next_pcb( planned );
    }
}
