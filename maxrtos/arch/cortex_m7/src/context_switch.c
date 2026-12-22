/**
 * @file context_switch.c
 * @brief C side of the context switch. PendSV is in context_switch.S.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "maxrtos/compiler.h"
#include "maxrtos/arch/cortex_m7/context_switch.h"
#include "maxrtos/arch/cortex_m7/idle.h"
#include "maxrtos/arch/cortex_m7/mpu_hw.h"
#include "maxrtos/arch/cortex_m7/fault_handlers.h"
#include "maxrtos/kernel/partition.h"

#define MAXRTOS_SCB_ICSR ( *( volatile uint32_t * ) 0xE000ED04UL )

#define MAXRTOS_SCB_SHPR3 ( *( volatile uint32_t * ) 0xE000ED20UL )

#define MAXRTOS_ICSR_PENDSVSET_BIT ( UINT32_C( 1 ) << 28U )

#define MAXRTOS_CONTROL_NPRIV ( UINT32_C( 1 ) )

/* CP10 and CP11 are the FPU. */
#define MAXRTOS_SCB_CPACR       ( *( volatile uint32_t * ) 0xE000ED88UL )
#define MAXRTOS_CPACR_CP10_CP11 ( UINT32_C( 0xF ) << 20U )

/* ASPEN: CONTROL.FPCA tracks FPU use. LSPEN: lazy stacking, so s0-s15 are
 * only saved if the handler uses the FPU. */
#define MAXRTOS_FPU_FPCCR       ( *( volatile uint32_t * ) 0xE000EF34UL )
#define MAXRTOS_FPCCR_ASPEN_BIT ( UINT32_C( 1 ) << 31U )
#define MAXRTOS_FPCCR_LSPEN_BIT ( UINT32_C( 1 ) << 30U )

/* FPSCR of a new context. */
#define MAXRTOS_FPU_FPDSCR ( *( volatile uint32_t * ) 0xE000EF3CUL )

/* PendSV takes the lowest priority, so a context switch never preempts an
 * interrupt handler. SysTick does too, unless partitions own interrupts (see
 * irq.c). */
#define MAXRTOS_SHPR3_PENDSV_LOWEST ( UINT32_C( 0xFF ) << 16U )

#define MAXRTOS_SHPR3_SYSTICK_LOWEST ( UINT32_C( 0xFF ) << 24U )

/* Used by context_switch.S. */
maxrtos_process_control_block_t * g_maxrtos_current_pcb = NULL;
maxrtos_process_control_block_t * g_maxrtos_next_pcb = NULL;

#define MAXRTOS_THUMB_BIT ( UINT32_C( 1 ) )

/* Only the Thumb bit set. */
#define MAXRTOS_INITIAL_XPSR ( 0x01000000UL )

_Static_assert(
    offsetof(
        maxrtos_process_control_block_t,
        stack_pointer ) == 0U,
    "context_switch.S expects stack_pointer at offset 0" );
_Static_assert(
    offsetof(
        maxrtos_process_control_block_t,
        stack_base ) == 4U,
    "context_switch.S expects stack_base at offset 4" );
_Static_assert(
    offsetof(
        maxrtos_process_control_block_t,
        stack_size ) == 8U,
    "context_switch.S expects stack_size at offset 8" );

/* A new process has no FPU state, so its saved context (context.inc) is, in
 * words from its stack pointer: r4-r11, EXC_RETURN and a basic frame. */
#define MAXRTOS_INITIAL_FRAME_WORDS ( 17U )

#define MAXRTOS_FRAME_EXC_RETURN ( 8U )
#define MAXRTOS_FRAME_R0         ( 9U )
#define MAXRTOS_FRAME_LR         ( 14U )
#define MAXRTOS_FRAME_PC         ( 15U )
#define MAXRTOS_FRAME_XPSR       ( 16U )

/* With FPU state, r0 is above s16-s31. */
#define MAXRTOS_FPU_SAVED_WORDS ( 16U )

/* Return to Thread mode on PSP with a basic frame. */
#define MAXRTOS_EXC_RETURN_BASIC  ( 0xFFFFFFFDUL )
#define MAXRTOS_EXC_RETURN_NO_FPU ( 0x10UL )

#define MAXRTOS_ARCH_STACK_ALIGNMENT ( 8U )

/* Room for the context of a process with FPU state. The code generator
 * requires more (MIN_STACK_SIZE in schema.py). */
#define MAXRTOS_ARCH_MIN_STACK_SIZE                                            \
    ( ( 50U * sizeof( uint32_t ) ) + ( MAXRTOS_ARCH_STACK_ALIGNMENT - 1U ) )

static void maxrtos_arch_process_return_trap( void )
{
    for( ;; )
    {
        __asm volatile( "bkpt #0" );
    }
}

maxrtos_status_t maxrtos_arch_init_stack(
    maxrtos_process_control_block_t * pcb )
{
    maxrtos_status_t status;
    uint32_t * frame_top;
    uint32_t * sp;

    status = MAXRTOS_ERR_INVALID_ARG;
    frame_top = NULL;
    sp = NULL;

    if( ( pcb != NULL ) && ( pcb->stack_base != NULL ) &&
        ( pcb->stack_size >= MAXRTOS_ARCH_MIN_STACK_SIZE ) &&
        ( pcb->entry != NULL ) )
    {
        frame_top = ( uint32_t * ) ( ( ( uintptr_t ) pcb->stack_base +
                                       ( uintptr_t ) pcb->stack_size ) &
                                     ~( ( uintptr_t ) 0x7U ) );

        /* cppcheck-suppress misra-c2012-18.4 */
        sp = frame_top - MAXRTOS_INITIAL_FRAME_WORDS;

        for( size_t i = 0U; i < MAXRTOS_INITIAL_FRAME_WORDS; i++ )
        {
            sp[ i ] = 0UL;
        }

        sp[ MAXRTOS_FRAME_EXC_RETURN ] = MAXRTOS_EXC_RETURN_BASIC;
        sp[ MAXRTOS_FRAME_R0 ] = ( uint32_t ) ( uintptr_t ) pcb->entry_arg;
        sp[ MAXRTOS_FRAME_LR ] =
            ( uint32_t ) ( uintptr_t ) maxrtos_arch_process_return_trap;
        sp[ MAXRTOS_FRAME_PC ] =
            /* cppcheck-suppress misra-c2012-11.1 */
            ( ( uint32_t ) ( uintptr_t ) pcb->entry ) | MAXRTOS_THUMB_BIT;
        sp[ MAXRTOS_FRAME_XPSR ] = MAXRTOS_INITIAL_XPSR;

        pcb->stack_pointer = ( void * ) sp;

        pcb->ipc_result_pending = false;

        status = MAXRTOS_OK;
    }

    return status;
}

void maxrtos_arch_set_current_pcb( maxrtos_process_control_block_t * pcb )
{
    g_maxrtos_current_pcb = pcb;
}

void maxrtos_arch_set_next_pcb( maxrtos_process_control_block_t * pcb )
{
    g_maxrtos_next_pcb = pcb;
}

maxrtos_process_control_block_t * maxrtos_arch_get_current_pcb( void )
{
    return g_maxrtos_current_pcb;
}

maxrtos_process_control_block_t * maxrtos_arch_get_next_pcb( void )
{
    return g_maxrtos_next_pcb;
}

static void maxrtos_arch_apply_privilege_for_next_pcb(
    maxrtos_process_control_block_t const * pcb )
{
    if( pcb != NULL )
    {
        uint32_t current;
        uint32_t wanted;

        __asm volatile( "mrs %0, control" : "=r"( current ) : : "memory" );

        if( maxrtos_arch_partition_is_privileged( pcb->partition_id ) == false )
        {
            wanted = current | MAXRTOS_CONTROL_NPRIV;
        }
        else
        {
            wanted = current & ~MAXRTOS_CONTROL_NPRIV;
        }

        /* Compare with the live register, in case something else changed it. */
        if( wanted != current )
        {
            __asm volatile( "msr control, %0" : : "r"( wanted ) : "memory" );

            __asm volatile( "isb" );
        }
    }
}

static void maxrtos_arch_apply_resume_result(
    maxrtos_process_control_block_t * pcb )
{
    if( ( pcb != NULL ) && ( pcb->ipc_result_pending == true ) &&
        ( pcb->stack_pointer != NULL ) )
    {
        uint32_t * frame;

        /* r0 of the saved frame is what the SVC wrapper returns. */
        frame = ( uint32_t * ) pcb->stack_pointer;
        if( ( frame[ MAXRTOS_FRAME_EXC_RETURN ] & MAXRTOS_EXC_RETURN_NO_FPU ) !=
            0U )
        {
            frame[ MAXRTOS_FRAME_R0 ] = ( uint32_t ) pcb->ipc_result;
        }
        else
        {
            frame[ MAXRTOS_FRAME_R0 + MAXRTOS_FPU_SAVED_WORDS ] =
                ( uint32_t ) pcb->ipc_result;
        }

        pcb->ipc_result_pending = false;
    }
}

/* flatten: one function, and one register save, on the yield path. */
MAXRTOS_FLATTEN maxrtos_process_control_block_t * maxrtos_arch_yield(
    maxrtos_process_control_block_t * current )
{
    maxrtos_process_control_block_t * const next =
        maxrtos_partition_yield( maxrtos_arch_get_partition_table(), current );

    if( next != NULL )
    {
        maxrtos_arch_apply_resume_result( next );
        g_maxrtos_next_pcb = next;
    }

    return next;
}

maxrtos_status_t maxrtos_arch_prepare_next_pcb(
    maxrtos_process_control_block_t * pcb )
{
    maxrtos_status_t status;

    status = maxrtos_arch_mpu_configure_for_next_pcb( pcb );

    if( status == MAXRTOS_OK )
    {
        maxrtos_arch_apply_privilege_for_next_pcb( pcb );
        maxrtos_arch_apply_resume_result( pcb );
    }

    return status;
}

void maxrtos_arch_request_context_switch( void )
{
    MAXRTOS_SCB_ICSR = MAXRTOS_ICSR_PENDSVSET_BIT;
}

void maxrtos_arch_context_switch_init( void )
{
    uint32_t shpr3;

    shpr3 = MAXRTOS_SCB_SHPR3;

    shpr3 &= ~( 0xFFUL << 16U );
    shpr3 &= ~( 0xFFUL << 24U );

    shpr3 |= MAXRTOS_SHPR3_PENDSV_LOWEST;
    shpr3 |= MAXRTOS_SHPR3_SYSTICK_LOWEST;

    MAXRTOS_SCB_SHPR3 = shpr3;

    MAXRTOS_SCB_CPACR |= MAXRTOS_CPACR_CP10_CP11;
    MAXRTOS_FPU_FPCCR |= MAXRTOS_FPCCR_ASPEN_BIT | MAXRTOS_FPCCR_LSPEN_BIT;
    MAXRTOS_FPU_FPDSCR = 0U;

    __asm volatile( "dsb" );
    __asm volatile( "isb" );

    maxrtos_arch_idle_init();
}

void maxrtos_arch_start_first_process( maxrtos_process_control_block_t * pcb )
{
    g_maxrtos_current_pcb = NULL;
    g_maxrtos_next_pcb = pcb;

    maxrtos_arch_request_context_switch();

    /* Take PendSV now, before the breakpoint below. */
    __asm volatile( "dsb" ::: "memory" );
    __asm volatile( "isb" ::: "memory" );

    for( ;; )
    {
        __asm volatile( "bkpt #0" );
    }
}
