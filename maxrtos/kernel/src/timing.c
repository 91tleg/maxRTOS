/**
 * @file timing.c
 * @brief Periodic release and deadline supervision.
 */

#include <stdint.h>

#include "maxrtos/config.h"
#include "maxrtos/kernel/bits.h"
#include "maxrtos/kernel/ipc_block.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/process.h"
#include "maxrtos/kernel/tick.h"
#include "maxrtos/kernel/timing.h"

_Static_assert(
    MAXRTOS_MAX_PROCESSES <= 32U,
    "pending deadline misses are kept in one 32-bit mask" );

/* One bit per process ID: a miss detected but not yet handled. */
static uint32_t s_pending_misses = 0U;

/* No timed event is due before this, so ticks until then skip scanning the
 * process pool. 0 makes the first tick scan. */
static maxrtos_time_t s_next_due = 0;

void maxrtos_kernel_timing_reset( void )
{
    s_pending_misses = 0U;
    s_next_due = 0;
}

void maxrtos_kernel_timing_note_due( maxrtos_time_t time )
{
    if( ( time != MAXRTOS_TIME_NONE ) && ( time < s_next_due ) )
    {
        s_next_due = time;
    }
}

bool maxrtos_kernel_timing_is_due( maxrtos_time_t now )
{
    return now >= s_next_due;
}

void maxrtos_kernel_timing_refresh_due( void )
{
    maxrtos_time_t earliest = MAXRTOS_TIME_NONE;

    for( maxrtos_process_id_t id = 0U;
         id < ( maxrtos_process_id_t ) MAXRTOS_MAX_PROCESSES;
         id++ )
    {
        maxrtos_process_control_block_t const * pcb = maxrtos_process_get( id );

        if( pcb != NULL )
        {
            if( pcb->wake_time < earliest )
            {
                earliest = pcb->wake_time;
            }

            if( pcb->deadline_time < earliest )
            {
                earliest = pcb->deadline_time;
            }
        }
    }

    s_next_due = earliest;
}

/* A point past the range of the clock is never reached. */
static maxrtos_time_t time_plus(
    maxrtos_time_t time,
    maxrtos_time_t duration )
{
    return ( duration < ( MAXRTOS_TIME_NONE - time ) ) ? ( time + duration )
                                                       : MAXRTOS_TIME_NONE;
}

static void arm_deadline( maxrtos_process_control_block_t * pcb )
{
    if( pcb->time_capacity > 0 )
    {
        pcb->deadline_time = time_plus( pcb->release_time, pcb->time_capacity );
        maxrtos_kernel_timing_note_due( pcb->deadline_time );
    }
    else
    {
        pcb->deadline_time = MAXRTOS_TIME_NONE;
    }
}

void maxrtos_process_rearm_timing(
    maxrtos_process_control_block_t * pcb,
    maxrtos_time_t now )
{
    if( pcb != NULL )
    {
        pcb->periodic_waiting = false;
        pcb->timed_waiting = false;
        pcb->restart_waiting = false;
        pcb->release_time = now;
        arm_deadline( pcb );
    }
}

void maxrtos_process_wait_for_release(
    maxrtos_process_control_block_t * pcb,
    maxrtos_time_t now )
{
    if( ( pcb != NULL ) && ( pcb->period > 0 ) )
    {
        maxrtos_time_t const last_release =
            now - ( ( now - pcb->release_time ) % pcb->period );

        pcb->periodic_waiting = false;
        pcb->timed_waiting = false;
        pcb->restart_waiting = true;
        pcb->deadline_time = MAXRTOS_TIME_NONE;
        pcb->wake_time = time_plus( last_release, pcb->period );
        maxrtos_kernel_timing_note_due( pcb->wake_time );
    }
}

maxrtos_status_t maxrtos_process_set_timing(
    maxrtos_process_id_t id,
    maxrtos_time_t period,
    maxrtos_time_t time_capacity )
{
    maxrtos_status_t status;
    maxrtos_process_control_block_t * pcb;
    maxrtos_time_t tick;

    pcb = maxrtos_process_get( id );
    tick = ( maxrtos_time_t ) maxrtos_kernel_tick_period();

    if( pcb == NULL )
    {
        status = MAXRTOS_ERR_INVALID_ID;
    }
    else if(
        ( period < 0 ) || ( time_capacity < 0 ) ||
        ( ( period > 0 ) && ( time_capacity > period ) ) )
    {
        status = MAXRTOS_ERR_INVALID_ARG;
    }
    else if( ( period > 0 ) && ( ( tick == 0 ) || ( ( period % tick ) != 0 ) ) )
    {
        /* Releases happen on ticks. */
        status = MAXRTOS_ERR_INVALID_ARG;
    }
    else
    {
        pcb->period = period;
        pcb->time_capacity = time_capacity;
        maxrtos_process_rearm_timing( pcb, maxrtos_kernel_time_now() );
        status = MAXRTOS_OK;
    }

    return status;
}

void maxrtos_kernel_rearm_all_timing( void )
{
    for( maxrtos_process_id_t id = 0U;
         id < ( maxrtos_process_id_t ) MAXRTOS_MAX_PROCESSES;
         id++ )
    {
        maxrtos_process_control_block_t * pcb = maxrtos_process_get( id );

        if( pcb != NULL )
        {
            maxrtos_process_rearm_timing( pcb, 0 );
        }
    }
}

maxrtos_status_t maxrtos_kernel_periodic_wait(
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t id,
    maxrtos_process_id_t * out_next_id )
{
    maxrtos_status_t status;
    maxrtos_process_control_block_t * pcb;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( ( table != NULL ) && ( out_next_id != NULL ) )
    {
        pcb = maxrtos_process_get( id );

        if( pcb == NULL )
        {
            status = MAXRTOS_ERR_INVALID_ID;
        }
        else if(
            ( pcb->state != MAXRTOS_PROCESS_STATE_RUNNING ) ||
            ( pcb->period == 0 ) )
        {
            status = MAXRTOS_ERR_INVALID_STATE;
        }
        else
        {
            maxrtos_time_t now;
            maxrtos_time_t next_release;

            now = maxrtos_kernel_time_now();
            next_release = time_plus( pcb->release_time, pcb->period );

            pcb->deadline_time = MAXRTOS_TIME_NONE;

            if( now >= next_release )
            {
                /* Overrun. */
                pcb->release_time = next_release;
                arm_deadline( pcb );
                status = MAXRTOS_OK;
            }
            else
            {
                status = maxrtos_partition_block_and_dispatch(
                    table, pcb->partition_id, id, out_next_id );

                if( status == MAXRTOS_OK )
                {
                    pcb->periodic_waiting = true;
                    pcb->wake_time = next_release;
                    maxrtos_kernel_timing_note_due( next_release );
                    status = MAXRTOS_PENDING;
                }
                else
                {
                    /* Could not block: the release is still open. */
                    arm_deadline( pcb );
                }
            }
        }
    }

    return status;
}

maxrtos_status_t maxrtos_kernel_timed_wait(
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t id,
    maxrtos_time_t delay,
    maxrtos_process_id_t * out_next_id )
{
    maxrtos_status_t status;
    maxrtos_process_control_block_t * pcb;
    maxrtos_time_t wake_time;

    status = MAXRTOS_ERR_INVALID_ARG;
    wake_time = MAXRTOS_TIME_NONE;

    if( ( table != NULL ) && ( out_next_id != NULL ) && ( delay >= 0 ) )
    {
        pcb = maxrtos_process_get( id );

        if( pcb == NULL )
        {
            status = MAXRTOS_ERR_INVALID_ID;
        }
        else if( pcb->state != MAXRTOS_PROCESS_STATE_RUNNING )
        {
            status = MAXRTOS_ERR_INVALID_STATE;
        }
        else if( delay == 0 )
        {
            status = MAXRTOS_OK;
        }
        else
        {
            status = maxrtos_kernel_time_after( delay, &wake_time );

            if( status == MAXRTOS_OK )
            {
                status = maxrtos_partition_block_and_dispatch(
                    table, pcb->partition_id, id, out_next_id );

                if( status == MAXRTOS_OK )
                {
                    pcb->timed_waiting = true;
                    pcb->wake_time = wake_time;
                    maxrtos_kernel_timing_note_due( wake_time );
                    status = MAXRTOS_PENDING;
                }
            }
        }
    }

    return status;
}

size_t maxrtos_kernel_release_periodic(
    maxrtos_partition_table_t * table,
    maxrtos_time_t now )
{
    size_t released = 0U;

    for( maxrtos_process_id_t id = 0U;
         id < ( maxrtos_process_id_t ) MAXRTOS_MAX_PROCESSES;
         id++ )
    {
        maxrtos_process_control_block_t * pcb = maxrtos_process_get( id );

        if( ( pcb != NULL ) &&
            ( pcb->state == MAXRTOS_PROCESS_STATE_BLOCKED ) &&
            ( pcb->periodic_waiting == true ) && ( now >= pcb->wake_time ) )
        {
            pcb->release_time = pcb->wake_time;
            pcb->wake_time = MAXRTOS_TIME_NONE;
            pcb->periodic_waiting = false;
            arm_deadline( pcb );

            if( maxrtos_ipc_resolve( table, id, MAXRTOS_OK ) == MAXRTOS_OK )
            {
                released++;
            }
        }
        else if(
            ( pcb != NULL ) &&
            ( pcb->state == MAXRTOS_PROCESS_STATE_BLOCKED ) &&
            ( pcb->timed_waiting == true ) && ( now >= pcb->wake_time ) )
        {
            pcb->wake_time = MAXRTOS_TIME_NONE;
            pcb->timed_waiting = false;

            if( maxrtos_ipc_resolve( table, id, MAXRTOS_OK ) == MAXRTOS_OK )
            {
                released++;
            }
        }
        else if(
            ( pcb != NULL ) &&
            ( pcb->state == MAXRTOS_PROCESS_STATE_BLOCKED ) &&
            ( pcb->restart_waiting == true ) && ( now >= pcb->wake_time ) )
        {
            pcb->release_time = pcb->wake_time;
            pcb->wake_time = MAXRTOS_TIME_NONE;
            pcb->restart_waiting = false;
            arm_deadline( pcb );

            /* Not returning from a call, so there is no result to deliver:
             * it would overwrite the entry argument. */
            if( maxrtos_partition_ready_process(
                    table, pcb->partition_id, id ) == MAXRTOS_OK )
            {
                released++;
            }
        }
        else
        {
            /* Not waiting for a release or a wake-up, or not yet due. */
        }
    }

    return released;
}

size_t maxrtos_kernel_check_deadlines(
    maxrtos_partition_table_t const * table,
    maxrtos_time_t now )
{
    size_t misses = 0U;

    for( maxrtos_process_id_t id = 0U;
         id < ( maxrtos_process_id_t ) MAXRTOS_MAX_PROCESSES;
         id++ )
    {
        maxrtos_process_control_block_t * pcb = maxrtos_process_get( id );

        if( ( pcb != NULL ) &&
            ( pcb->state != MAXRTOS_PROCESS_STATE_SUSPENDED ) &&
            ( pcb->deadline_time != MAXRTOS_TIME_NONE ) &&
            ( now >= pcb->deadline_time ) &&
            ( pcb->partition_id < MAXRTOS_MAX_PARTITIONS ) )
        {
            /* Disarm even if halted. */
            pcb->deadline_time = MAXRTOS_TIME_NONE;

            if( table->halted[ pcb->partition_id ] == false )
            {
                pcb->deadline_misses++;
                s_pending_misses |= ( UINT32_C( 1 ) << id );
                misses++;
            }
        }
    }

    return misses;
}

bool maxrtos_kernel_take_deadline_miss( maxrtos_process_id_t * out_id )
{
    bool taken = false;

    if( ( out_id != NULL ) && ( s_pending_misses != 0U ) )
    {
        maxrtos_process_id_t id;

        id = ( maxrtos_process_id_t ) maxrtos_kernel_lowest_set_bit(
            s_pending_misses );

        s_pending_misses &= ~( UINT32_C( 1 ) << id );
        *out_id = id;
        taken = true;
    }

    return taken;
}
