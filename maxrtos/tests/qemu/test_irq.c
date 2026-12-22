/**
 * @file test_irq.c
 * @brief Partition interrupts on the NVIC: taken only in the owner's slot,
 *        preempting a lower-priority process at once, waking from idle, and
 *        dead after the partition halts.
 *
 * The lines are set pending by software, from the tick.
 */

#include "harness.h"
#include "fpu_test.h"
#include "maxrtos/irq.h"
#include "maxrtos/kernel/tick.h"

#define NVIC_ISER0 ( *( volatile uint32_t * ) 0xE000E100UL )
#define NVIC_ISPR0 ( *( volatile uint32_t * ) 0xE000E200UL )

#define CONTROL_IRQ     ( 20U )
#define APPLICATION_IRQ ( 21U )

#define ROUNDS ( 4U )

enum
{
    C_CONTROL_FIRED,
    C_APP_FIRED,
    C_BAD_STATUS,
    C_TIMED_OUT,
    C_AUX_LOOPS,
    C_FPU_BAD,
    C_APP_FAULT /* set by the poll: the application driver must fault */
};

static void control_main( void * arg )
{
    ( void ) arg;

    if( maxrtos_irq_wait( APPLICATION_IRQ, 0 ) != MAXRTOS_ERR_INVALID_ID )
    {
        EMU_RES[ C_BAD_STATUS ]++;
    }

    if( maxrtos_irq_wait( CONTROL_IRQ, EMU_TICKS( 2U ) ) !=
        MAXRTOS_ERR_TIMEOUT )
    {
        EMU_RES[ C_BAD_STATUS ]++;
    }

    EMU_RES[ C_TIMED_OUT ] = 1U;

    for( ;; )
    {
        if( maxrtos_irq_wait( CONTROL_IRQ, MAXRTOS_TIMEOUT_INFINITE ) !=
            MAXRTOS_OK )
        {
            EMU_RES[ C_BAD_STATUS ]++;
        }

        EMU_RES[ C_CONTROL_FIRED ]++;
    }
}

/* Interrupted by its partition's line, with live FPU registers. */
static void control_aux( void * arg )
{
    uint32_t n = 0U;

    ( void ) arg;

    for( ;; )
    {
        uint32_t want[ 32 ];
        uint32_t got[ 32 ];
        uint32_t i;

        fp_make_pattern( want, 1U, n++ );
        fp_load( want );

        for( i = 0U; i < 500U; i++ )
        {
            __asm volatile( "nop" );
        }

        fp_store( got );

        for( i = 0U; i < 32U; i++ )
        {
            if( got[ i ] != want[ i ] )
            {
                EMU_RES[ C_FPU_BAD ]++;
            }
        }

        EMU_RES[ C_AUX_LOOPS ]++;
    }
}

/* Alone in its partition, so its slot idles while it waits. */
static void application_main( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        if( maxrtos_irq_wait( APPLICATION_IRQ, MAXRTOS_TIMEOUT_INFINITE ) !=
            MAXRTOS_OK )
        {
            EMU_RES[ C_BAD_STATUS ]++;
        }

        EMU_RES[ C_APP_FIRED ]++;

        if( EMU_RES[ C_APP_FAULT ] != 0U )
        {
            /* Halt with the line armed. */
            ( void ) maxrtos_irq_wait( APPLICATION_IRQ, 0 );
            __asm volatile( "udf #0" );
        }
    }
}

void emu_test_setup( void )
{
    EMU_CREATE( control_main, PARTITION_ID_control, control_main );
    EMU_CREATE( control_aux, PARTITION_ID_control, control_aux );
    EMU_CREATE( application_main, PARTITION_ID_application, application_main );
}

typedef enum
{
    PEND_IN_OTHER_SLOT,
    AWAIT_DEFERRED,
    PEND_IN_OWN_SLOT,
    PEND_IN_IDLE_SLOT,
    PEND_FOR_FAULT,
    PEND_AFTER_HALT,
    STAYS_DEAD
} phase_t;

int emu_test_poll( uint32_t tick )
{
    static phase_t phase = PEND_IN_OTHER_SLOT;
    static uint32_t round = 0U;
    static uint32_t expected = 0U;
    static uint32_t dead_ticks = 0U;
    static maxrtos_partition_id_t previous = MAXRTOS_INVALID_PARTITION_ID;

    maxrtos_partition_id_t const slot = maxrtos_kernel_slot_partition();
    bool const boundary = ( slot != previous );

    previous = slot;

    if( EMU_RES[ C_BAD_STATUS ] != 0U )
    {
        return EMU_FAILED( "unexpected wait status" );
    }

    if( EMU_RES[ C_FPU_BAD ] != 0U )
    {
        return EMU_FAILED( "FPU registers changed across an interrupt" );
    }

    /* Both drivers must be waiting first. */
    if( ( tick < 20U ) || ( EMU_RES[ C_TIMED_OUT ] == 0U ) )
    {
        return EMU_RUNNING;
    }

    switch( phase )
    {
        case PEND_IN_OTHER_SLOT:
            /* At the boundary, just after the line was disabled. */
            if( boundary && ( slot == PARTITION_ID_application ) )
            {
                NVIC_ISPR0 = 1UL << CONTROL_IRQ;
                phase = AWAIT_DEFERRED;
            }
            break;

        case AWAIT_DEFERRED:
            if( slot == PARTITION_ID_application )
            {
                if( ( EMU_RES[ C_CONTROL_FIRED ] != expected ) ||
                    ( ( NVIC_ISER0 & ( 1UL << CONTROL_IRQ ) ) != 0U ) )
                {
                    return EMU_FAILED( "taken outside the owner's slot" );
                }
            }
            else if( !boundary )
            {
                expected++;

                if( EMU_RES[ C_CONTROL_FIRED ] != expected )
                {
                    return EMU_FAILED( "not taken in the owner's slot" );
                }

                phase = PEND_IN_OWN_SLOT;
            }
            else
            {
                /* The owner's slot starts now. */
            }
            break;

        case PEND_IN_OWN_SLOT:
            /* Early in the slot, so it has a tick left. */
            if( boundary && ( slot == PARTITION_ID_control ) )
            {
                NVIC_ISPR0 = 1UL << CONTROL_IRQ;
                phase = PEND_IN_IDLE_SLOT;
            }
            break;

        case PEND_IN_IDLE_SLOT:
            /* One tick after the pend the driver has run, so the handler
             * switched to it and did not leave that to the tick. */
            if( ( slot == PARTITION_ID_control ) && !boundary &&
                ( EMU_RES[ C_CONTROL_FIRED ] == expected ) )
            {
                return EMU_FAILED( "did not preempt at once" );
            }

            if( boundary && ( slot == PARTITION_ID_application ) )
            {
                expected++;

                if( EMU_RES[ C_CONTROL_FIRED ] != expected )
                {
                    return EMU_FAILED( "interrupt lost or repeated" );
                }

                NVIC_ISPR0 = 1UL << APPLICATION_IRQ;
                phase = PEND_FOR_FAULT;
            }
            break;

        case PEND_FOR_FAULT:
            if( boundary && ( slot == PARTITION_ID_application ) )
            {
                if( EMU_RES[ C_APP_FIRED ] != ( round + 1U ) )
                {
                    return EMU_FAILED( "idle slot was not woken" );
                }

                round++;

                if( round < ROUNDS )
                {
                    phase = PEND_IN_OTHER_SLOT;
                }
                else
                {
                    EMU_RES[ C_APP_FAULT ] = 1U;
                    NVIC_ISPR0 = 1UL << APPLICATION_IRQ;
                    phase = PEND_AFTER_HALT;
                }
            }
            break;

        case PEND_AFTER_HALT:
            if( boundary && ( slot == PARTITION_ID_control ) )
            {
                NVIC_ISPR0 = 1UL << APPLICATION_IRQ;
                phase = STAYS_DEAD;
            }
            break;

        case STAYS_DEAD:
            if( ( ( NVIC_ISER0 & ( 1UL << APPLICATION_IRQ ) ) != 0U ) ||
                ( EMU_RES[ C_APP_FIRED ] != ( ROUNDS + 1U ) ) )
            {
                return EMU_FAILED( "a halted partition's line is live" );
            }

            if( ++dead_ticks >= 30U )
            {
                return ( EMU_RES[ C_AUX_LOOPS ] > 100U )
                           ? EMU_PASS
                           : EMU_FAILED( "the other process did not run" );
            }
            break;

        default:
            return EMU_FAILED( "bad phase" );
    }

    return EMU_RUNNING;
}
