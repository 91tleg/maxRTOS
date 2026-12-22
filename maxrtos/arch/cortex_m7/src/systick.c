/**
 * @file systick.c
 * @brief Cortex-M7 SysTick integration.
 */

#include <stdint.h>
#include <stddef.h>

#include "maxrtos/arch/cortex_m7/systick.h"
#include "maxrtos/kernel/process.h"
#include "maxrtos/kernel/tick.h"
#include "maxrtos/arch/cortex_m7/context_switch.h"
#include "maxrtos/arch/cortex_m7/idle.h"
#include "maxrtos/arch/cortex_m7/fault_handlers.h"
#include "maxrtos/arch/cortex_m7/irq.h"
#include "maxrtos/kernel/timing.h"

static maxrtos_frame_schedule_t const * s_frame_schedule = NULL;
static maxrtos_partition_table_t * s_partition_table = NULL;

void maxrtos_arch_systick_init(
    maxrtos_frame_schedule_t const * schedule,
    maxrtos_partition_table_t * table )
{
    s_frame_schedule = schedule;
    s_partition_table = table;
}

maxrtos_frame_schedule_t const * maxrtos_arch_get_frame_schedule( void )
{
    return s_frame_schedule;
}

void maxrtos_arch_systick( void )
{
    maxrtos_process_id_t next_id;

    /* Ignore ticks until the scheduler starts. */
    if( ( s_frame_schedule != NULL ) && ( s_partition_table != NULL ) &&
        ( maxrtos_arch_get_next_pcb() != NULL ) )
    {
        maxrtos_status_t tick_status;
        maxrtos_process_id_t missed_id;

        /* Handle the last tick's deadline misses before dispatching. */
        while( maxrtos_kernel_take_deadline_miss( &missed_id ) == true )
        {
            maxrtos_process_control_block_t * missed_pcb;

            missed_pcb = maxrtos_process_get( missed_id );

            if( missed_pcb != NULL )
            {
                maxrtos_arch_handle_process_fault(
                    missed_pcb, MAXRTOS_FAULT_DEADLINE_EXCEEDED );
            }
        }

        tick_status = maxrtos_kernel_on_tick(
            s_frame_schedule, s_partition_table, &next_id );

        /* The slot may have passed to another partition. */
        maxrtos_arch_irq_sync();

        if( ( tick_status == MAXRTOS_ERR_PARTITION_HALTED ) ||
            ( tick_status == MAXRTOS_ERR_QUEUE_EMPTY ) )
        {
            /* Idle, so the previous partition's process does not run in
             * this slot. */
            if( maxrtos_arch_get_next_pcb() != maxrtos_arch_idle_pcb() )
            {
                maxrtos_arch_set_next_pcb( maxrtos_arch_idle_pcb() );
                maxrtos_arch_request_context_switch();
            }
        }
        else if( tick_status == MAXRTOS_OK )
        {
            maxrtos_process_control_block_t * next_pcb;

            next_pcb = maxrtos_process_get( next_id );

            /* Against the next process, not the current one: an interrupt
             * may have requested a switch that has not happened yet. */
            if( ( next_pcb != NULL ) &&
                ( next_pcb != maxrtos_arch_get_next_pcb() ) )
            {
                maxrtos_arch_set_next_pcb( next_pcb );
                maxrtos_arch_request_context_switch();
            }
        }
        else
        {
            /* Keep the running process. */
        }
    }
}
