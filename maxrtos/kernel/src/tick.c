/**
 * @file tick.c
 * @brief Implementation of the kernel tick-to-dispatch interface.
 *
 * The kernel owns the authoritative system tick. Each call to
 * maxrtos_kernel_on_tick() advances the kernel tick by one.
 *
 * Kernel services such as timed waits can query the current tick
 * through maxrtos_kernel_tick_now() without requiring the tick
 * value.
 */

#include <stdint.h>

#include "maxrtos/kernel/tick.h"
#include "maxrtos/kernel/frame.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/ipc_block.h"
#include "maxrtos/kernel/timing.h"

/* A 64-bit read is not atomic. The kernel reads this only where a tick
 * update cannot be half done; application interrupt handlers must not. */
static maxrtos_time_t s_current_tick = 0;

/* Position in the major frame. Avoids a 64-bit modulo on every tick. */
static maxrtos_tick_t s_frame_tick = 0U;

maxrtos_status_t maxrtos_kernel_on_tick(
    maxrtos_frame_schedule_t const * sched,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t * out_next_id )
{
    maxrtos_status_t status;
    maxrtos_partition_id_t active_partition_id;

    status = maxrtos_frame_partition_at_tick(
        sched, s_frame_tick, &active_partition_id );

    s_current_tick++;
    s_frame_tick++;

    if( ( sched != NULL ) &&
        ( s_frame_tick >= sched->major_frame_length_ticks ) )
    {
        s_frame_tick = 0U;
    }

    /* The scans below walk the whole process pool, so they run only when a
     * timeout, release or deadline can actually be due. */
    if( maxrtos_kernel_timing_is_due( s_current_tick ) )
    {
        /* Resume processes whose timed IPC wait has expired before choosing
         * what to run, so a timed-out process can run in its own slot. A
         * wait of N ticks, started when the tick counter read T, expires
         * when the counter reaches T + N. */
        ( void ) maxrtos_ipc_expire_timeouts( table, s_current_tick );

        /* Periodic releases first, so a process released at this tick is
         * judged against its new deadline; then record any deadline that
         * has passed. */
        ( void ) maxrtos_kernel_release_periodic( table, s_current_tick );
        ( void ) maxrtos_kernel_check_deadlines( table, s_current_tick );

        maxrtos_kernel_timing_refresh_due();
    }

    if( status == MAXRTOS_OK )
    {
        status = maxrtos_partition_dispatch(
            table, active_partition_id, out_next_id );
    }

    return status;
}

maxrtos_status_t maxrtos_kernel_tick_after(
    maxrtos_tick_t timeout,
    maxrtos_time_t * out_wake_tick )
{
    maxrtos_status_t status;

    status = MAXRTOS_ERR_INVALID_ARG;

    if( out_wake_tick != NULL )
    {
        status = MAXRTOS_OK;

        if( timeout == MAXRTOS_TIMEOUT_INFINITE )
        {
            *out_wake_tick = MAXRTOS_TIME_NONE;
        }
        else if(
            ( maxrtos_time_t ) timeout >=
            ( MAXRTOS_TIME_NONE - s_current_tick ) )
        {
            status = MAXRTOS_ERR_OVERFLOW;
        }
        else
        {
            *out_wake_tick = s_current_tick + ( maxrtos_time_t ) timeout;
        }
    }

    return status;
}

maxrtos_time_t maxrtos_kernel_tick_now( void )
{
    return s_current_tick;
}

void maxrtos_kernel_tick_reset( void )
{
    maxrtos_kernel_tick_set( 0 );
}

void maxrtos_kernel_tick_set( maxrtos_time_t now )
{
    s_current_tick = now;
    s_frame_tick = 0U;

    /* The due bound was in the old timeline: scan on the next tick. */
    maxrtos_kernel_timing_note_due( 0 );
}
