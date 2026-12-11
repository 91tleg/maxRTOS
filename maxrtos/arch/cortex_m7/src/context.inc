/*
 * Context save and restore, shared by PendSV_Handler and SVC_Handler.
 *
 * Saved context, from a process's stack_pointer upwards:
 *
 *   r4-r11, EXC_RETURN
 *   s16-s31             only with FPU state
 *   exception frame     basic, or extended with FPU state
 *
 * A process has FPU state once it has executed an FPU instruction, and
 * EXC_RETURN bit 4 is then clear.
 *
 * The PCB's stack_pointer, stack_base and stack_size members shall be at
 * offsets 0, 4 and 8.
 */

/* Bytes saved below the exception frame, and the frame itself. */
#define BASIC_SOFT_BYTES 36
#define BASIC_HARD_BYTES 32
#define FPU_SOFT_BYTES   100
#define FPU_HARD_BYTES   104

/* Branch to \bad unless the context can be saved: the process runs in Thread
 * mode on PSP, and its stack pointer leaves room for the context below and
 * the frame above, inside its own stack. The handlers write there with
 * privilege, outside the MPU.
 *
 * In: r0 = PCB, lr = EXC_RETURN. Out: r1 = PSP. Uses r2, r3, r12. */
    .macro CHECK_CONTEXT bad
    orr     r2, lr, #0x10
    cmn     r2, #3                /* 0xFFFFFFED or 0xFFFFFFFD */
    bne.w   \bad
    mrs     r1, psp
    ldrd    r2, r3, [r0, #4]      /* pcb->stack_base, pcb->stack_size */
    subs    r12, r1, r2           /* bytes below the stack pointer */
    blo.w   \bad
    subs    r3, r3, r12           /* bytes from the stack pointer to the top */
    blo.w   \bad
    tst     lr, #0x10
    beq     40f
    cmp     r12, #BASIC_SOFT_BYTES
    it      hs
    cmphs   r3, #BASIC_HARD_BYTES
    blo.w   \bad
    b       41f
40:
    cmp     r12, #FPU_SOFT_BYTES
    it      hs
    cmphs   r3, #FPU_HARD_BYTES
    blo.w   \bad
41:
    .endm

/* Save a context CHECK_CONTEXT passed. With FPU state, the vstmdb also makes
 * the hardware write s0-s15 and FPSCR into the frame (lazy stacking).
 *
 * In: r0 = PCB, r1 = PSP, lr = EXC_RETURN. */
    .macro SAVE_CONTEXT
    tst     lr, #0x10
    it      eq
    vstmdbeq r1!, {s16-s31}
    stmdb   r1!, {r4-r11, lr}
    str     r1, [r0]              /* pcb->stack_pointer */
    .endm

/* Restore a context. If the outgoing process had FPU state and the incoming
 * one has none, wipe the FPU registers, so it cannot read them. They are
 * therefore always zero while a process without FPU state runs.
 *
 * In: r0 = PCB, r12 = outgoing EXC_RETURN. Out: lr = EXC_RETURN, PSP set.
 * Uses r1, r2. */
    .macro RESTORE_CONTEXT
    ldr     r1, [r0]              /* pcb->stack_pointer */
    ldmia   r1!, {r4-r11, lr}
    tst     lr, #0x10
    bne     50f
    vldmia  r1!, {s16-s31}
    b       51f
50:
    tst     r12, #0x10
    bne     51f
    ldr     r2, =maxrtos_arch_fpu_zeros
    vldmia  r2, {s0-s31}
    movs    r2, #0
    vmsr    fpscr, r2
51:
    msr     psp, r1
    .endm
