/**
 * @file tick.c
 * @brief Kernel time and the work done on each tick.
 */

#include <stdint.h>

#include "maxrtos/kernel/tick.h"
#include "maxrtos/kernel/frame.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/ipc_block.h"
#include "maxrtos/kernel/timing.h"

/* A 64-bit read is not atomic. The kernel reads this only where a tick
 * update cannot be half done; application interrupt handlers must not. */
static maxrtos_time_t s_now = 0;

static uint32_t s_tick_period_ns = 0U;

/* Position in the major frame. Avoids a 64-bit modulo every tick. */
static maxrtos_tick_t s_frame_tick = 0U;

static maxrtos_partition_id_t s_slot_partition = MAXRTOS_INVALID_PARTITION_ID;

static maxrtos_status_t take_frame_position(
    maxrtos_frame_schedule_t const * sched,
    maxrtos_partition_id_t * out_partition_id )
{
    maxrtos_status_t const status = maxrtos_frame_partition_at_tick(
        sched, s_frame_tick, out_partition_id );

    s_frame_tick++;

    if( ( sched != NULL ) &&
        ( s_frame_tick >= sched->major_frame_length_ticks ) )
    {
        s_frame_tick = 0U;
    }

    return status;
}

maxrtos_status_t maxrtos_kernel_dispatch_slot(
    maxrtos_frame_schedule_t const * sched,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t * out_next_id )
{
    maxrtos_status_t status;
    maxrtos_partition_id_t partition_id;

    status = take_frame_position( sched, &partition_id );

    if( status == MAXRTOS_OK )
    {
        s_slot_partition = partition_id;
        status = maxrtos_partition_dispatch( table, partition_id, out_next_id );
    }

    return status;
}

maxrtos_status_t maxrtos_kernel_on_tick(
    maxrtos_frame_schedule_t const * sched,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t * out_next_id )
{
    s_now += ( maxrtos_time_t ) s_tick_period_ns;

    /* These scan every process, so only run when something is due. */
    if( maxrtos_kernel_timing_is_due( s_now ) )
    {
        /* Before dispatch, so a timed-out process can run in this slot. */
        ( void ) maxrtos_ipc_expire_timeouts( table, s_now );

        /* Releases first, so a released process is judged against its new
         * deadline. */
        ( void ) maxrtos_kernel_release_periodic( table, s_now );
        ( void ) maxrtos_kernel_check_deadlines( table, s_now );

        maxrtos_kernel_timing_refresh_due();
    }

    return maxrtos_kernel_dispatch_slot( sched, table, out_next_id );
}

maxrtos_status_t maxrtos_kernel_time_after(
    maxrtos_time_t timeout,
    maxrtos_time_t * out_wake_time )
{
    maxrtos_status_t status;
    maxrtos_time_t from_next_tick;

    status = MAXRTOS_ERR_INVALID_ARG;

    /* Counting from the next tick keeps a wait from ending early. */
    from_next_tick = ( timeout > 0 ) ? ( maxrtos_time_t ) s_tick_period_ns : 0;

    if( ( out_wake_time != NULL ) && ( timeout >= MAXRTOS_TIMEOUT_INFINITE ) )
    {
        status = MAXRTOS_OK;

        if( timeout == MAXRTOS_TIMEOUT_INFINITE )
        {
            *out_wake_time = MAXRTOS_TIME_NONE;
        }
        else if( timeout >= ( MAXRTOS_TIME_NONE - s_now - from_next_tick ) )
        {
            status = MAXRTOS_ERR_OVERFLOW;
        }
        else
        {
            *out_wake_time = s_now + from_next_tick + timeout;
        }
    }

    return status;
}

void maxrtos_kernel_tick_period_set( uint32_t period_ns )
{
    s_tick_period_ns = period_ns;
}

uint32_t maxrtos_kernel_tick_period( void )
{
    return s_tick_period_ns;
}

maxrtos_partition_id_t maxrtos_kernel_slot_partition( void )
{
    return s_slot_partition;
}

maxrtos_time_t maxrtos_kernel_time_now( void )
{
    return s_now;
}

void maxrtos_kernel_tick_reset( void )
{
    maxrtos_kernel_time_set( 0 );
}

/* cppcheck-suppress staticFunction ; Also called by tests. */
void maxrtos_kernel_time_set( maxrtos_time_t now )
{
    s_now = now;
    s_frame_tick = 0U;
    s_slot_partition = MAXRTOS_INVALID_PARTITION_ID;

    /* The due time belongs to the old clock. */
    maxrtos_kernel_timing_note_due( 0 );
}
