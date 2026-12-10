/**
 * @file fault_recovery.c
 * @brief Health-monitor fault recovery.
 */

#include <stdbool.h>
#include <stddef.h>

#include "maxrtos/config.h"
#include "maxrtos/kernel/fault_recovery.h"
#include "maxrtos/kernel/process.h"
#include "maxrtos/kernel/mutex.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/scheduler.h"
#include "maxrtos/kernel/tick.h"
#include "maxrtos/kernel/timing.h"
#include "maxrtos/kernel/waitlist.h"

static void maxrtos_fault_recovery_cancel_wait(
    maxrtos_process_control_block_t * pcb )
{
    if( pcb->waitlist != NULL )
    {
        ( void ) maxrtos_waitlist_remove( pcb->waitlist, pcb->id );
    }

    pcb->waitlist = NULL;
    pcb->wake_time = MAXRTOS_TIME_NONE;
    pcb->ipc_operation.kind = MAXRTOS_IPC_OP_NONE;
    pcb->ipc_result_pending = false;
}

/* The faulting process may be running, ready or blocked (a deadline miss). */
static maxrtos_status_t maxrtos_fault_recovery_restart(
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t id )
{
    maxrtos_status_t status;
    maxrtos_process_control_block_t * pcb;

    pcb = maxrtos_process_get( id );
    status = MAXRTOS_OK;

    /* Its peers must not stay locked out. */
    maxrtos_kernel_mutex_release_all( table, id );

    if( pcb == NULL )
    {
        status = MAXRTOS_ERR_INVALID_ID;
    }
    else if( pcb->state == MAXRTOS_PROCESS_STATE_RUNNING )
    {
        status = maxrtos_process_set_state( id, MAXRTOS_PROCESS_STATE_READY );

        if( status == MAXRTOS_OK )
        {
            status = maxrtos_partition_add_process( table, id );
        }

        if( status == MAXRTOS_OK )
        {
            table->current_id[ pcb->partition_id ] = MAXRTOS_INVALID_PROCESS_ID;
        }
    }
    else if( pcb->state == MAXRTOS_PROCESS_STATE_BLOCKED )
    {
        maxrtos_fault_recovery_cancel_wait( pcb );

        /* A mutex holder may have been raised for it. */
        maxrtos_kernel_mutex_refresh_priorities( table );

        status = maxrtos_process_set_state( id, MAXRTOS_PROCESS_STATE_READY );

        if( status == MAXRTOS_OK )
        {
            status = maxrtos_partition_add_process( table, id );
        }
    }
    else
    {
        /* READY is already queued; SUSPENDED stays suspended. */
    }

    if( ( status == MAXRTOS_OK ) && ( pcb != NULL ) )
    {
        if( ( pcb->period > 0 ) &&
            ( pcb->state == MAXRTOS_PROCESS_STATE_READY ) )
        {
            /* A periodic process starts again at its next release. */
            status = maxrtos_scheduler_remove_process(
                &table->scheduler_ctx[ pcb->partition_id ], id );

            if( status == MAXRTOS_OK )
            {
                status = maxrtos_process_set_state(
                    id, MAXRTOS_PROCESS_STATE_BLOCKED );
                maxrtos_process_wait_for_release(
                    pcb, maxrtos_kernel_time_now() );
            }
        }
        else
        {
            maxrtos_process_rearm_timing( pcb, maxrtos_kernel_time_now() );
        }
    }

    return status;
}

static void maxrtos_fault_recovery_halt(
    maxrtos_partition_table_t * table,
    maxrtos_partition_id_t partition_id )
{
    table->halted[ partition_id ] = true;

    /* A waiter left on a port would still take or deliver a message. */
    for( maxrtos_process_id_t id = 0U;
         id < ( maxrtos_process_id_t ) MAXRTOS_MAX_PROCESSES;
         id++ )
    {
        maxrtos_process_control_block_t * pcb = maxrtos_process_get( id );

        if( ( pcb != NULL ) && ( pcb->partition_id == partition_id ) &&
            ( pcb->waitlist != NULL ) )
        {
            maxrtos_fault_recovery_cancel_wait( pcb );
        }
    }
}

maxrtos_status_t maxrtos_fault_recovery_handle(
    maxrtos_health_monitor_t const * hm,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t faulting_process_id,
    maxrtos_fault_type_t fault_type,
    maxrtos_hm_action_t * out_action )
{
    maxrtos_status_t status;
    maxrtos_process_control_block_t const * pcb;

    status = MAXRTOS_ERR_INVALID_ARG;
    pcb = NULL;

    if( ( hm != NULL ) && ( table != NULL ) && ( out_action != NULL ) )
    {
        pcb = maxrtos_process_get( faulting_process_id );

        if( pcb == NULL )
        {
            status = MAXRTOS_ERR_INVALID_ID;
        }
        else
        {
            status = maxrtos_hm_get_policy(
                hm, pcb->partition_id, fault_type, out_action );

            if( status == MAXRTOS_OK )
            {
                switch( *out_action )
                {
                    case MAXRTOS_HM_ACTION_IGNORE:
                        status = MAXRTOS_OK;
                        break;

                    case MAXRTOS_HM_ACTION_RESTART_PROCESS:
                        status = maxrtos_fault_recovery_restart(
                            table, faulting_process_id );
                        break;

                    case MAXRTOS_HM_ACTION_HALT_PARTITION:
                        maxrtos_fault_recovery_halt( table, pcb->partition_id );
                        status = MAXRTOS_OK;
                        break;

                    default:
                        status = MAXRTOS_ERR_INVALID_STATE;
                        break;
                }
            }
        }
    }

    return status;
}
