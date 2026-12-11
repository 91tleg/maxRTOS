/**
 * @file context_switch.S
 * @brief Cortex-M7 PendSV context switch.
 *
 * Saves the outgoing process, prepares the incoming one (MPU, privilege and
 * pending blocking-call result) with one call to
 * maxrtos_arch_prepare_next_pcb(), and returns to it using PSP. The saved
 * context is described in context.inc.
 *
 * A process whose context cannot be saved safely is handled as having
 * faulted (maxrtos_arch_context_invalid()) and its context is discarded.
 *
 * g_maxrtos_current_pcb may be NULL during the first context switch, or when
 * a faulting process's context was discarded.
 *
 * @pre
 * g_maxrtos_next_pcb references a valid process control block.
 *
 * @post
 * The incoming process is configured and restored, and
 * g_maxrtos_current_pcb references it before exception return.
 */

    .syntax unified
    .cpu cortex-m7
    .fpu fpv5-d16
    .thumb

#include "context.inc"

#define FPCCR 0xE000EF34

    .section .rodata.maxrtos_arch_fpu_zeros
    .align  3
    .global maxrtos_arch_fpu_zeros
maxrtos_arch_fpu_zeros:
    .space  128

    .section .text.PendSV_Handler
    .global PendSV_Handler
    .type PendSV_Handler, %function
    .thumb_func

PendSV_Handler:
    /* Preserve EXC_RETURN and keep the stack 8-byte aligned for C calls. */
    push    {r0, lr}

    /* Protect scheduler state and process context during the switch. */
    cpsid   i

    ldr     r0, =g_maxrtos_current_pcb
    ldr     r0, [r0]
    cmp     r0, #0
    beq.w   1f

    CHECK_CONTEXT 7f
    SAVE_CONTEXT
    mov     r5, lr                /* r4 and r5 are free once saved */
    b       4f

7:
    /* The context cannot be saved. Handle the process as faulted; this
     * discards its context and picks the next process. */
    bl      maxrtos_arch_context_invalid

1:
    /* No context to save: the first switch, or a context that was discarded.
     * The FPU registers may hold its values, so have them wiped. */
    movs    r5, #0

    /* A discarded process may still owe the lazy stacking of s0-s15 into a
     * frame that is no longer there (FPCCR.LSPACT), and the next FPU
     * instruction would write it into the stack the replacement context is
     * built on. Cancel it. */
    ldr     r2, [sp, #4]          /* the EXC_RETURN pushed on entry */
    tst     r2, #0x10
    bne     4f

    ldr     r1, =FPCCR
    ldr     r2, [r1]
    bic     r2, r2, #1
    str     r2, [r1]
    dsb
    isb

4:
    /* Configure the incoming process before restoring its context. */
    ldr     r4, =g_maxrtos_next_pcb
    ldr     r4, [r4]
    mov     r0, r4
    bl      maxrtos_arch_prepare_next_pcb

    cmp     r0, #0
    beq     2f
    b       maxrtos_mpu_configure_failed

2:
    mov     r0, r4
    mov     r12, r5
    add     sp, sp, #8            /* the entry push is no longer needed */
    RESTORE_CONTEXT

    /* Publish the incoming process before returning to Thread mode. */
    ldr     r3, =g_maxrtos_current_pcb
    str     r0, [r3]

    cpsie   i
    bx      lr

    .size PendSV_Handler, . - PendSV_Handler

/* MPU configuration failure is fatal. Call the hook directly: a BKPT only
 * reaches the HardFault handler (and so the hook) when no debug monitor is
 * enabled. Handler mode is privileged, so the hook may run here. */
    .section .text.maxrtos_mpu_configure_failed
    .type maxrtos_mpu_configure_failed, %function
    .thumb_func
maxrtos_mpu_configure_failed:
    bl      maxrtos_arch_fatal
    b       maxrtos_mpu_configure_failed
    .size maxrtos_mpu_configure_failed, . - maxrtos_mpu_configure_failed
