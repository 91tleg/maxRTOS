/**
 * @file svc.S
 * @brief Cortex-M7 SVC exception entry.
 *
 * A yield stays within its partition, so the MPU and privilege do not change
 * and this handler switches processes itself. Every other call extracts the
 * SVC immediate and calls maxrtos_arch_svc_dispatch() with the frame pointer
 * and SVC number; the dispatcher may update stacked r0 before exception
 * return. A process's frame is checked before it is read.
 *
 * @pre
 * The caller executed `svc #N`.
 */
    .syntax unified
    .cpu cortex-m7
    .fpu fpv5-d16
    .thumb

#include "context.inc"

/* MAXRTOS_SVC_YIELD */
#define SVC_YIELD 0

    .section .text.SVC_Handler
    .global SVC_Handler
    .type SVC_Handler, %function
    .thumb_func

SVC_Handler:
    /* The usual case: a process whose whole context could be saved, which
     * also puts its frame inside its stack. */
    ldr     r0, =g_maxrtos_current_pcb
    ldr     r0, [r0]
    cmp     r0, #0
    beq.w   9f
    CHECK_CONTEXT 9f

    /* The stacked PC is at offset 24; SVC is the preceding halfword. */
    ldr     r2, [r1, #24]
    ldrb    r2, [r2, #-2]
    cmp     r2, #SVC_YIELD
    bne     7f

    push    {r0, lr}
    bl      maxrtos_arch_yield    /* returns the next PCB, or NULL */
    mov     r2, r0
    pop     {r0, lr}
    cmp     r2, #0
    beq     8f

    mrs     r1, psp
    SAVE_CONTEXT
    mov     r12, lr
    mov     r0, r2
    RESTORE_CONTEXT
    ldr     r2, =g_maxrtos_current_pcb
    str     r0, [r2]
8:
    bx      lr

7:
    /* Any other call. */
    push    {r4, lr}              /* keeps the stack 8-byte aligned */
    mov     r0, r1
    mov     r1, r2
    bl      maxrtos_arch_svc_dispatch
    pop     {r4, lr}
    bx      lr

9:
    /* Not from a process, or one without room for its context. */
    push    {r4, lr}

    /* EXC_RETURN bit 2: 0 = MSP, 1 = PSP. */
    tst     lr, #0x4
    ite     eq
    mrseq   r0, msp
    mrsne   r0, psp
    beq     1f

    mov     r4, r0
    bl      maxrtos_arch_svc_frame_ok
    cmp     r0, #0
    beq     2f
    mov     r0, r4

1:
    ldr     r1, [r0, #24]
    ldrb    r1, [r1, #-2]

    bl      maxrtos_arch_svc_dispatch

2:
    pop     {r4, lr}
    bx      lr

    .size SVC_Handler, . - SVC_Handler
