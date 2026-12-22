/**
 * @file svc.c
 * @brief C-side SVC dispatch.
 *
 * Runs privileged, so every address a caller passes is checked first: the
 * kernel must not touch memory the caller could not access itself.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "maxrtos/arch/cortex_m7/svc.h"
#include "maxrtos/arch/cortex_m7/context_switch.h"
#include "maxrtos/arch/cortex_m7/fault_handlers.h"
#include "maxrtos/arch/cortex_m7/idle.h"
#include "maxrtos/arch/cortex_m7/irq.h"
#include "maxrtos/arch/cortex_m7/mpu_hw.h"
#include "maxrtos/arch/cortex_m7/port.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/process.h"
#include "maxrtos/kernel/mutex.h"
#include "maxrtos/kernel/queue_port.h"
#include "maxrtos/kernel/sampling_port.h"
#include "maxrtos/kernel/semaphore.h"
#include "maxrtos/kernel/buffer.h"
#include "maxrtos/kernel/irq.h"
#include "maxrtos/kernel/tick.h"
#include "maxrtos/kernel/timing.h"

/* With link-time optimization the handlers are otherwise folded into
 * maxrtos_arch_svc_dispatch(), and every call, including the short yield, pays
 * for the larger register save and stack frame. */
#define MAXRTOS_SVC_NOINLINE __attribute__( ( noinline ) )

/* For the handoff paths: inline everything they call. */
#define MAXRTOS_SVC_FLATTEN __attribute__( ( flatten ) )

_Static_assert(
    ( uint32_t ) MAXRTOS_SVC_YIELD == 0U,
    "svc.S expects yield to be 0" );

/* r0-r3, r12, lr, pc and xPSR. */
#define MAXRTOS_SVC_FRAME_BYTES ( 32U )

static void maxrtos_arch_svc_invalid( void );

static maxrtos_time_t maxrtos_arch_svc_time_arg(
    uint32_t low,
    uint32_t high )
{
    uint64_t const bits = ( ( uint64_t ) high << 32U ) | low;

    return ( maxrtos_time_t ) bits;
}

static void maxrtos_arch_svc_yield( uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_queue_send(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_queue_receive(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_queue_count(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_periodic_wait(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_mutex_lock(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_mutex_unlock(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_semaphore_wait(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_semaphore_signal(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_semaphore_status(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_buffer_send(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_buffer_receive(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_buffer_status(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_timed_wait(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_time_get(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_sampling_write(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_sampling_read(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_irq_wait(
    uint32_t * stacked_args );

MAXRTOS_SVC_NOINLINE static void maxrtos_arch_svc_preempt_check( void );

bool maxrtos_arch_svc_frame_ok( uint32_t const * frame )
{
    maxrtos_process_control_block_t const * pcb;
    bool ok;

    pcb = maxrtos_arch_get_current_pcb();
    ok = false;

    /* The hardware cannot save a frame to memory the process cannot write,
     * but the SVC still runs. NULL means that fault already removed the
     * caller. */
    if( pcb != NULL )
    {
        uintptr_t const address = ( uintptr_t ) frame;
        uintptr_t const base = ( uintptr_t ) pcb->stack_base;

        ok = ( address >= base ) &&
             ( ( address - base ) <=
               ( pcb->stack_size - MAXRTOS_SVC_FRAME_BYTES ) );

        if( !ok )
        {
            maxrtos_arch_handle_fault( MAXRTOS_FAULT_MEMORY_ACCESS );
        }
    }

    return ok;
}

void maxrtos_arch_svc_dispatch(
    uint32_t * stacked_args,
    uint8_t svc_number )
{
    if( stacked_args == NULL )
    {
        maxrtos_arch_svc_invalid();
    }

    switch( ( maxrtos_svc_number_t ) svc_number )
    {
        case MAXRTOS_SVC_YIELD:
        {
            maxrtos_arch_svc_yield( stacked_args );
            break;
        }

        case MAXRTOS_SVC_QUEUE_SEND:
        {
            maxrtos_arch_svc_queue_send( stacked_args );
            break;
        }

        case MAXRTOS_SVC_QUEUE_RECEIVE:
        {
            maxrtos_arch_svc_queue_receive( stacked_args );
            break;
        }

        case MAXRTOS_SVC_QUEUE_COUNT:
        {
            maxrtos_arch_svc_queue_count( stacked_args );
            break;
        }

        case MAXRTOS_SVC_PERIODIC_WAIT:
        {
            maxrtos_arch_svc_periodic_wait( stacked_args );
            break;
        }

        case MAXRTOS_SVC_MUTEX_LOCK:
        {
            maxrtos_arch_svc_mutex_lock( stacked_args );
            break;
        }

        case MAXRTOS_SVC_MUTEX_UNLOCK:
        {
            maxrtos_arch_svc_mutex_unlock( stacked_args );
            break;
        }

        case MAXRTOS_SVC_SEMAPHORE_WAIT:
        {
            maxrtos_arch_svc_semaphore_wait( stacked_args );
            break;
        }

        case MAXRTOS_SVC_SEMAPHORE_SIGNAL:
        {
            maxrtos_arch_svc_semaphore_signal( stacked_args );
            break;
        }

        case MAXRTOS_SVC_SEMAPHORE_STATUS:
        {
            maxrtos_arch_svc_semaphore_status( stacked_args );
            break;
        }

        case MAXRTOS_SVC_BUFFER_SEND:
        {
            maxrtos_arch_svc_buffer_send( stacked_args );
            break;
        }

        case MAXRTOS_SVC_BUFFER_RECEIVE:
        {
            maxrtos_arch_svc_buffer_receive( stacked_args );
            break;
        }

        case MAXRTOS_SVC_BUFFER_STATUS:
        {
            maxrtos_arch_svc_buffer_status( stacked_args );
            break;
        }

        case MAXRTOS_SVC_TIMED_WAIT:
        {
            maxrtos_arch_svc_timed_wait( stacked_args );
            break;
        }

        case MAXRTOS_SVC_TIME_GET:
        {
            maxrtos_arch_svc_time_get( stacked_args );
            break;
        }

        case MAXRTOS_SVC_SAMPLING_WRITE:
        {
            maxrtos_arch_svc_sampling_write( stacked_args );
            break;
        }

        case MAXRTOS_SVC_SAMPLING_READ:
        {
            maxrtos_arch_svc_sampling_read( stacked_args );
            break;
        }

        case MAXRTOS_SVC_IRQ_WAIT:
        {
            maxrtos_arch_svc_irq_wait( stacked_args );
            break;
        }

        default:
        {
            /* An unknown number is a fault of the caller alone. */
            maxrtos_arch_handle_fault( MAXRTOS_FAULT_ILLEGAL_INSTRUCTION );
            break;
        }
    }

    /* A call that makes a higher-priority process of this partition READY
     * preempts the caller at once. Yield does its own switch; time and
     * sampling calls make nothing READY. */
    if( ( svc_number != ( uint8_t ) MAXRTOS_SVC_YIELD ) &&
        ( svc_number != ( uint8_t ) MAXRTOS_SVC_TIME_GET ) &&
        ( svc_number != ( uint8_t ) MAXRTOS_SVC_SAMPLING_WRITE ) &&
        ( svc_number != ( uint8_t ) MAXRTOS_SVC_SAMPLING_READ ) )
    {
        maxrtos_arch_svc_preempt_check();
    }
}

static void maxrtos_arch_svc_invalid( void )
{
    maxrtos_arch_fatal();
}

/* SVC_Handler usually switches on a yield itself (maxrtos_arch_yield()). This
 * is for a caller it could not, whose context PendSV will check. */
static void maxrtos_arch_svc_yield( uint32_t * stacked_args )
{
    maxrtos_process_control_block_t * const current_pcb =
        maxrtos_arch_get_current_pcb();

    ( void ) stacked_args;

    if( current_pcb != NULL )
    {
        maxrtos_process_control_block_t * const next_pcb =
            maxrtos_partition_yield(
                maxrtos_arch_get_partition_table(), current_pcb );

        if( next_pcb != NULL )
        {
            maxrtos_arch_set_next_pcb( next_pcb );
            maxrtos_arch_request_context_switch();
        }
    }
}

/* On MAXRTOS_PENDING the caller is blocked, and next_id is the process to run
 * or MAXRTOS_INVALID_PROCESS_ID to idle. The caller's r0 is left alone: its
 * result is delivered on resume by maxrtos_arch_apply_resume_result(). */
static void maxrtos_arch_svc_finish_wait(
    uint32_t * stacked_args,
    maxrtos_status_t status,
    maxrtos_process_id_t next_id )
{
    if( status == MAXRTOS_PENDING )
    {
        maxrtos_process_control_block_t * next_pcb;

        if( next_id == MAXRTOS_INVALID_PROCESS_ID )
        {
            next_pcb = maxrtos_arch_idle_pcb();
        }
        else
        {
            next_pcb = maxrtos_process_get( next_id );
        }

        if( next_pcb == NULL )
        {
            maxrtos_arch_svc_invalid();
        }

        maxrtos_arch_set_next_pcb( next_pcb );
        maxrtos_arch_request_context_switch();
    }
    else
    {
        stacked_args[ 0 ] = ( uint32_t ) status;
    }
}

MAXRTOS_SVC_FLATTEN static void maxrtos_arch_svc_queue_send(
    uint32_t * stacked_args )
{
    maxrtos_queue_port_id_t port_id;
    uint32_t message_address;
    uint32_t message_size;
    maxrtos_time_t timeout;
    maxrtos_process_control_block_t const * current_pcb;
    maxrtos_partition_table_t * partition_table;
    maxrtos_process_id_t next_id;
    maxrtos_status_t status;

    port_id = ( maxrtos_queue_port_id_t ) stacked_args[ 0 ];
    message_address = stacked_args[ 1 ];
    message_size = stacked_args[ 2 ];
    timeout = maxrtos_arch_svc_time_arg( stacked_args[ 3 ], stacked_args[ 4 ] );

    current_pcb = maxrtos_arch_get_current_pcb();
    partition_table = maxrtos_arch_get_partition_table();
    next_id = MAXRTOS_INVALID_PROCESS_ID;

    if( ( current_pcb == NULL ) || ( partition_table == NULL ) )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else if(
        maxrtos_arch_mpu_partition_owns_range(
            current_pcb->partition_id, message_address, message_size ) ==
        false )
    {
        status = MAXRTOS_ERR_INVALID_ARG;
    }
    else
    {
        status = maxrtos_kernel_queue_port_send(
            port_id,
            ( void const * ) MAXRTOS_PORT_UADDR_TO_PTR( message_address ),
            ( size_t ) message_size,
            timeout,
            partition_table,
            current_pcb->id,
            &next_id );
    }

    maxrtos_arch_svc_finish_wait( stacked_args, status, next_id );
}

static void maxrtos_arch_svc_queue_receive( uint32_t * stacked_args )
{
    maxrtos_queue_port_id_t port_id;
    uint32_t buffer_address;
    uint32_t buffer_size;
    maxrtos_time_t timeout;
    maxrtos_process_control_block_t const * current_pcb;
    maxrtos_partition_table_t * partition_table;
    maxrtos_process_id_t next_id;
    maxrtos_status_t status;

    port_id = ( maxrtos_queue_port_id_t ) stacked_args[ 0 ];
    buffer_address = stacked_args[ 1 ];
    buffer_size = stacked_args[ 2 ];
    timeout = maxrtos_arch_svc_time_arg( stacked_args[ 3 ], stacked_args[ 4 ] );

    current_pcb = maxrtos_arch_get_current_pcb();
    partition_table = maxrtos_arch_get_partition_table();
    next_id = MAXRTOS_INVALID_PROCESS_ID;

    if( ( current_pcb == NULL ) || ( partition_table == NULL ) )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else if(
        maxrtos_arch_mpu_partition_owns_range(
            current_pcb->partition_id, buffer_address, buffer_size ) == false )
    {
        status = MAXRTOS_ERR_INVALID_ARG;
    }
    else
    {
        status = maxrtos_kernel_queue_port_receive(
            port_id,
            ( void * ) MAXRTOS_PORT_UADDR_TO_PTR( buffer_address ),
            ( size_t ) buffer_size,
            timeout,
            partition_table,
            current_pcb->id,
            &next_id );
    }

    maxrtos_arch_svc_finish_wait( stacked_args, status, next_id );
}

static void maxrtos_arch_svc_queue_count( uint32_t * stacked_args )
{
    maxrtos_process_control_block_t const * current_pcb;

    current_pcb = maxrtos_arch_get_current_pcb();

    if( current_pcb != NULL )
    {
        /* A port the caller may not use reports no messages. */
        stacked_args[ 0 ] = ( uint32_t ) maxrtos_kernel_queue_port_count(
            ( maxrtos_queue_port_id_t ) stacked_args[ 0 ], current_pcb->id );
    }
    else
    {
        stacked_args[ 0 ] = 0U;
    }
}

static void maxrtos_arch_svc_periodic_wait( uint32_t * stacked_args )
{
    maxrtos_process_control_block_t const * current_pcb;
    maxrtos_partition_table_t * partition_table;
    maxrtos_process_id_t next_id;
    maxrtos_status_t status;

    current_pcb = maxrtos_arch_get_current_pcb();
    partition_table = maxrtos_arch_get_partition_table();
    next_id = MAXRTOS_INVALID_PROCESS_ID;

    if( ( current_pcb == NULL ) || ( partition_table == NULL ) )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else
    {
        status = maxrtos_kernel_periodic_wait(
            partition_table, current_pcb->id, &next_id );
    }

    maxrtos_arch_svc_finish_wait( stacked_args, status, next_id );
}

static void maxrtos_arch_svc_timed_wait( uint32_t * stacked_args )
{
    maxrtos_process_control_block_t const * current_pcb;
    maxrtos_partition_table_t * partition_table;
    maxrtos_process_id_t next_id;
    maxrtos_status_t status;

    maxrtos_time_t delay;

    delay = maxrtos_arch_svc_time_arg( stacked_args[ 0 ], stacked_args[ 1 ] );
    current_pcb = maxrtos_arch_get_current_pcb();
    partition_table = maxrtos_arch_get_partition_table();
    next_id = MAXRTOS_INVALID_PROCESS_ID;

    if( ( current_pcb == NULL ) || ( partition_table == NULL ) )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else
    {
        status = maxrtos_kernel_timed_wait(
            partition_table, current_pcb->id, delay, &next_id );
    }

    maxrtos_arch_svc_finish_wait( stacked_args, status, next_id );
}

MAXRTOS_SVC_FLATTEN static void maxrtos_arch_svc_preempt_check( void )
{
    maxrtos_process_control_block_t const * caller;
    maxrtos_partition_table_t * table;

    caller = maxrtos_arch_get_current_pcb();
    table = maxrtos_arch_get_partition_table();

    /* A caller that blocked has already been replaced by the best READY
     * process. */
    if( ( caller != NULL ) && ( table != NULL ) &&
        ( caller->state == MAXRTOS_PROCESS_STATE_RUNNING ) &&
        ( caller->partition_id < MAXRTOS_MAX_PARTITIONS ) &&
        maxrtos_scheduler_has_higher(
            &table->scheduler_ctx[ caller->partition_id ], caller->priority ) )
    {
        maxrtos_process_id_t next_id;

        if( ( maxrtos_partition_dispatch(
                  table, caller->partition_id, &next_id ) == MAXRTOS_OK ) &&
            ( next_id != caller->id ) )
        {
            maxrtos_process_control_block_t * next_pcb;

            next_pcb = maxrtos_process_get( next_id );

            if( next_pcb != NULL )
            {
                maxrtos_arch_set_next_pcb( next_pcb );
                maxrtos_arch_request_context_switch();
            }
        }
    }
}

static void maxrtos_arch_svc_sampling_write( uint32_t * stacked_args )
{
    maxrtos_process_control_block_t const * current_pcb;
    uint32_t message_address;
    uint32_t message_size;
    maxrtos_status_t status;

    message_address = stacked_args[ 1 ];
    message_size = stacked_args[ 2 ];
    current_pcb = maxrtos_arch_get_current_pcb();

    if( current_pcb == NULL )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else if(
        maxrtos_arch_mpu_partition_owns_range(
            current_pcb->partition_id, message_address, message_size ) ==
        false )
    {
        status = MAXRTOS_ERR_INVALID_ARG;
    }
    else
    {
        status = maxrtos_kernel_sampling_port_write(
            ( maxrtos_sampling_port_id_t ) stacked_args[ 0 ],
            ( void const * ) MAXRTOS_PORT_UADDR_TO_PTR( message_address ),
            ( size_t ) message_size,
            current_pcb->id );
    }

    stacked_args[ 0 ] = ( uint32_t ) status;
}

static void maxrtos_arch_svc_sampling_read( uint32_t * stacked_args )
{
    maxrtos_process_control_block_t const * current_pcb;
    uint32_t buffer_address;
    uint32_t buffer_size;
    maxrtos_status_t status;

    buffer_address = stacked_args[ 1 ];
    buffer_size = stacked_args[ 2 ];
    current_pcb = maxrtos_arch_get_current_pcb();

    if( current_pcb == NULL )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else if(
        maxrtos_arch_mpu_partition_owns_range(
            current_pcb->partition_id, buffer_address, buffer_size ) == false )
    {
        status = MAXRTOS_ERR_INVALID_ARG;
    }
    else
    {
        status = maxrtos_kernel_sampling_port_read(
            ( maxrtos_sampling_port_id_t ) stacked_args[ 0 ],
            ( void * ) MAXRTOS_PORT_UADDR_TO_PTR( buffer_address ),
            ( size_t ) buffer_size,
            current_pcb->id );
    }

    stacked_args[ 0 ] = ( uint32_t ) status;
}

static void maxrtos_arch_svc_time_get( uint32_t * stacked_args )
{
    uint64_t const now = ( uint64_t ) maxrtos_kernel_time_now();

    stacked_args[ 0 ] = ( uint32_t ) now;
    stacked_args[ 1 ] = ( uint32_t ) ( now >> 32U );
}

static void maxrtos_arch_svc_mutex_lock( uint32_t * stacked_args )
{
    maxrtos_process_control_block_t const * current_pcb;
    maxrtos_partition_table_t * partition_table;
    maxrtos_process_id_t next_id;
    maxrtos_status_t status;

    current_pcb = maxrtos_arch_get_current_pcb();
    partition_table = maxrtos_arch_get_partition_table();
    next_id = MAXRTOS_INVALID_PROCESS_ID;

    if( ( current_pcb == NULL ) || ( partition_table == NULL ) )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else
    {
        status = maxrtos_kernel_mutex_lock(
            ( maxrtos_mutex_id_t ) stacked_args[ 0 ],
            maxrtos_arch_svc_time_arg( stacked_args[ 1 ], stacked_args[ 2 ] ),
            partition_table,
            current_pcb->id,
            &next_id );
    }

    maxrtos_arch_svc_finish_wait( stacked_args, status, next_id );
}

MAXRTOS_SVC_FLATTEN static void maxrtos_arch_svc_mutex_unlock(
    uint32_t * stacked_args )
{
    maxrtos_process_control_block_t const * current_pcb;
    maxrtos_partition_table_t * partition_table;
    maxrtos_status_t status;

    current_pcb = maxrtos_arch_get_current_pcb();
    partition_table = maxrtos_arch_get_partition_table();

    if( ( current_pcb == NULL ) || ( partition_table == NULL ) )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else
    {
        /* A woken waiter of higher priority preempts the caller before this
         * call returns to it. */
        status = maxrtos_kernel_mutex_unlock(
            ( maxrtos_mutex_id_t ) stacked_args[ 0 ],
            partition_table,
            current_pcb->id );
    }

    stacked_args[ 0 ] = ( uint32_t ) status;
}

static void maxrtos_arch_svc_semaphore_wait( uint32_t * stacked_args )
{
    maxrtos_process_control_block_t const * current_pcb;
    maxrtos_partition_table_t * partition_table;
    maxrtos_process_id_t next_id;
    maxrtos_status_t status;

    current_pcb = maxrtos_arch_get_current_pcb();
    partition_table = maxrtos_arch_get_partition_table();
    next_id = MAXRTOS_INVALID_PROCESS_ID;

    if( ( current_pcb == NULL ) || ( partition_table == NULL ) )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else
    {
        status = maxrtos_kernel_semaphore_wait(
            ( maxrtos_semaphore_id_t ) stacked_args[ 0 ],
            maxrtos_arch_svc_time_arg( stacked_args[ 1 ], stacked_args[ 2 ] ),
            partition_table,
            current_pcb->id,
            &next_id );
    }

    maxrtos_arch_svc_finish_wait( stacked_args, status, next_id );
}

static void maxrtos_arch_svc_irq_wait( uint32_t * stacked_args )
{
    maxrtos_process_control_block_t const * current_pcb;
    maxrtos_partition_table_t * partition_table;
    maxrtos_process_id_t next_id;
    maxrtos_status_t status;

    current_pcb = maxrtos_arch_get_current_pcb();
    partition_table = maxrtos_arch_get_partition_table();
    next_id = MAXRTOS_INVALID_PROCESS_ID;

    if( ( current_pcb == NULL ) || ( partition_table == NULL ) )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else
    {
        status = maxrtos_kernel_irq_wait(
            ( maxrtos_irq_t ) stacked_args[ 0 ],
            maxrtos_arch_svc_time_arg( stacked_args[ 1 ], stacked_args[ 2 ] ),
            partition_table,
            current_pcb->id,
            &next_id );
    }

    maxrtos_arch_svc_finish_wait( stacked_args, status, next_id );

    /* The wait may have armed the line. */
    maxrtos_arch_irq_sync();
}

static void maxrtos_arch_svc_semaphore_signal( uint32_t * stacked_args )
{
    maxrtos_process_control_block_t const * current_pcb;
    maxrtos_partition_table_t * partition_table;
    maxrtos_status_t status;

    current_pcb = maxrtos_arch_get_current_pcb();
    partition_table = maxrtos_arch_get_partition_table();

    if( ( current_pcb == NULL ) || ( partition_table == NULL ) )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else
    {
        status = maxrtos_kernel_semaphore_signal(
            ( maxrtos_semaphore_id_t ) stacked_args[ 0 ],
            partition_table,
            current_pcb->id );
    }

    stacked_args[ 0 ] = ( uint32_t ) status;
}

static void maxrtos_arch_svc_buffer_send( uint32_t * stacked_args )
{
    maxrtos_buffer_id_t id;
    uint32_t message_address;
    uint32_t message_size;
    maxrtos_time_t timeout;
    maxrtos_process_control_block_t const * current_pcb;
    maxrtos_partition_table_t * partition_table;
    maxrtos_process_id_t next_id;
    maxrtos_status_t status;

    id = ( maxrtos_buffer_id_t ) stacked_args[ 0 ];
    message_address = stacked_args[ 1 ];
    message_size = stacked_args[ 2 ];
    timeout = maxrtos_arch_svc_time_arg( stacked_args[ 3 ], stacked_args[ 4 ] );

    current_pcb = maxrtos_arch_get_current_pcb();
    partition_table = maxrtos_arch_get_partition_table();
    next_id = MAXRTOS_INVALID_PROCESS_ID;

    if( ( current_pcb == NULL ) || ( partition_table == NULL ) )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else if(
        maxrtos_arch_mpu_partition_owns_range(
            current_pcb->partition_id, message_address, message_size ) ==
        false )
    {
        status = MAXRTOS_ERR_INVALID_ARG;
    }
    else
    {
        status = maxrtos_kernel_buffer_send(
            id,
            ( void const * ) MAXRTOS_PORT_UADDR_TO_PTR( message_address ),
            ( size_t ) message_size,
            timeout,
            partition_table,
            current_pcb->id,
            &next_id );
    }

    maxrtos_arch_svc_finish_wait( stacked_args, status, next_id );
}

static void maxrtos_arch_svc_buffer_receive( uint32_t * stacked_args )
{
    maxrtos_buffer_id_t id;
    uint32_t buffer_address;
    uint32_t buffer_size;
    maxrtos_time_t timeout;
    maxrtos_process_control_block_t const * current_pcb;
    maxrtos_partition_table_t * partition_table;
    maxrtos_process_id_t next_id;
    maxrtos_status_t status;

    id = ( maxrtos_buffer_id_t ) stacked_args[ 0 ];
    buffer_address = stacked_args[ 1 ];
    buffer_size = stacked_args[ 2 ];
    timeout = maxrtos_arch_svc_time_arg( stacked_args[ 3 ], stacked_args[ 4 ] );

    current_pcb = maxrtos_arch_get_current_pcb();
    partition_table = maxrtos_arch_get_partition_table();
    next_id = MAXRTOS_INVALID_PROCESS_ID;

    if( ( current_pcb == NULL ) || ( partition_table == NULL ) )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else if(
        maxrtos_arch_mpu_partition_owns_range(
            current_pcb->partition_id, buffer_address, buffer_size ) == false )
    {
        status = MAXRTOS_ERR_INVALID_ARG;
    }
    else
    {
        status = maxrtos_kernel_buffer_receive(
            id,
            ( void * ) MAXRTOS_PORT_UADDR_TO_PTR( buffer_address ),
            ( size_t ) buffer_size,
            timeout,
            partition_table,
            current_pcb->id,
            &next_id );
    }

    maxrtos_arch_svc_finish_wait( stacked_args, status, next_id );
}

static void maxrtos_arch_svc_buffer_status( uint32_t * stacked_args )
{
    maxrtos_process_control_block_t const * current_pcb;
    uint32_t out_address;
    maxrtos_status_t status;

    current_pcb = maxrtos_arch_get_current_pcb();
    out_address = stacked_args[ 1 ];

    if( current_pcb == NULL )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else if(
        ( out_address % sizeof( uint32_t ) != 0U ) ||
        ( maxrtos_arch_mpu_partition_owns_range(
              current_pcb->partition_id,
              out_address,
              sizeof( maxrtos_buffer_status_t ) ) == false ) )
    {
        status = MAXRTOS_ERR_INVALID_ARG;
    }
    else
    {
        status = maxrtos_kernel_buffer_get_status(
            ( maxrtos_buffer_id_t ) stacked_args[ 0 ],
            current_pcb->id,
            ( maxrtos_buffer_status_t * ) MAXRTOS_PORT_UADDR_TO_PTR(
                out_address ) );
    }

    stacked_args[ 0 ] = ( uint32_t ) status;
}

static void maxrtos_arch_svc_semaphore_status( uint32_t * stacked_args )
{
    maxrtos_process_control_block_t const * current_pcb;
    uint32_t out_address;
    maxrtos_status_t status;

    current_pcb = maxrtos_arch_get_current_pcb();
    out_address = stacked_args[ 1 ];

    if( current_pcb == NULL )
    {
        status = MAXRTOS_ERR_INVALID_STATE;
    }
    else if(
        ( out_address % sizeof( uint32_t ) != 0U ) ||
        ( maxrtos_arch_mpu_partition_owns_range(
              current_pcb->partition_id,
              out_address,
              sizeof( maxrtos_semaphore_status_t ) ) == false ) )
    {
        status = MAXRTOS_ERR_INVALID_ARG;
    }
    else
    {
        status = maxrtos_kernel_semaphore_get_status(
            ( maxrtos_semaphore_id_t ) stacked_args[ 0 ],
            current_pcb->id,
            ( maxrtos_semaphore_status_t * ) MAXRTOS_PORT_UADDR_TO_PTR(
                out_address ) );
    }

    stacked_args[ 0 ] = ( uint32_t ) status;
}
