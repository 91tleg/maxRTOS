/**
 * @file tick.c
 * @brief Implementation of the kernel tick-to-dispatch interface.
 *
 * The kernel owns the authoritative system time. Each call to
 * maxrtos_kernel_on_tick() advances it by one tick period.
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

/* Position in the major frame. Avoids a 64-bit modulo on every tick. */
static maxrtos_tick_t s_frame_tick = 0U;

/* Return the partition at the current frame position, then advance it. */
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

maxrtos_status_t maxrtos_kernel_dispatch_first(
    maxrtos_frame_schedule_t const * sched,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t * out_next_id )
{
    maxrtos_status_t status;
    maxrtos_partition_id_t partition_id;

    status = take_frame_position( sched, &partition_id );

    if( status == MAXRTOS_OK )
    {
        status = maxrtos_partition_dispatch( table, partition_id, out_next_id );
    }

    return status;
}

maxrtos_status_t maxrtos_kernel_on_tick(
    maxrtos_frame_schedule_t const * sched,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t * out_next_id )
{
    maxrtos_status_t status;
    maxrtos_partition_id_t active_partition_id;

    status = take_frame_position( sched, &active_partition_id );
    s_now += ( maxrtos_time_t ) s_tick_period_ns;

    /* The scans below walk the whole process pool, so they run only when a
     * timeout, release or deadline can actually be due. */
    if( maxrtos_kernel_timing_is_due( s_now ) )
    {
        /* Resume processes whose timed IPC wait has expired before choosing
         * what to run, so a timed-out process can run in its own slot. */
        ( void ) maxrtos_ipc_expire_timeouts( table, s_now );

        /* Periodic releases first, so a process released at this tick is
         * judged against its new deadline; then record any deadline that
         * has passed. */
        ( void ) maxrtos_kernel_release_periodic( table, s_now );
        ( void ) maxrtos_kernel_check_deadlines( table, s_now );

        maxrtos_kernel_timing_refresh_due();
    }

    if( status == MAXRTOS_OK )
    {
        status = maxrtos_partition_dispatch(
            table, active_partition_id, out_next_id );
    }

    return status;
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

maxrtos_time_t maxrtos_kernel_time_now( void )
{
    return s_now;
}

void maxrtos_kernel_tick_reset( void )
{
    maxrtos_kernel_time_set( 0 );
}

void maxrtos_kernel_time_set( maxrtos_time_t now )
{
    s_now = now;
    s_frame_tick = 0U;

    /* The due bound was in the old timeline: scan on the next tick. */
    maxrtos_kernel_timing_note_due( 0 );
}
