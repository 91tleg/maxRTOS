/**
 * @file context_switch.h
 * @brief Cortex-M7 context-switch interface.
 *
 * Provides the architecture-specific interface for process stack
 * initialization, context-switch state management, and context switching, by
 * PendSV or, for a yield, by the SVC handler.
 *
 * FPU. Every process may use the FPU, and what it leaves there never reaches
 * another process. A process has no FPU state until its first FPU
 * instruction, and a switch saves nothing for it. Switching from a process
 * with FPU state to one without wipes the registers. A privileged process
 * that clears CONTROL.FPCA itself gives up that protection for its own
 * values.
 *
 * Stack. Each process needs room for its saved context and for the exception
 * frame its system calls and interrupts stack: 68 bytes, or 204 with FPU
 * state. The handlers check the stack pointer against the process's stack
 * before they write the context, and handle a process that left it as having
 * faulted (see maxrtos_arch_context_invalid()), so a process that overflows or
 * moves its stack cannot make them overwrite someone else's memory.
 *
 * Handlers. The kernel's own exception handlers (SysTick, SVC, PendSV) are
 * compiled soft-float and never touch the FPU registers. An application
 * interrupt handler may use the FPU, but what it leaves in the registers may
 * be read by a process without FPU state.
 */

#ifndef MAXRTOS_ARCH_CORTEX_M7_CONTEXT_SWITCH_H
#define MAXRTOS_ARCH_CORTEX_M7_CONTEXT_SWITCH_H

#include <stdbool.h>

#include "maxrtos/kernel/process.h"

extern maxrtos_process_control_block_t * g_maxrtos_current_pcb;
extern maxrtos_process_control_block_t * g_maxrtos_next_pcb;

/**
 * @brief Handle a process whose context the PendSV handler cannot save.
 *
 * Called by the PendSV handler, with interrupts masked, before it writes
 * anything to the outgoing process's stack, when that process's stack pointer
 * is not inside the stack it was given (or leaves too little room for the
 * context). Applying the health monitor
 * policy for a memory access fault to the process discards the context and
 * names the next process. If the policy lets the process continue there is
 * nothing valid to continue with, and the kernel stops through
 * maxrtos_arch_fatal().
 *
 * Not for application use.
 */
void maxrtos_arch_context_invalid( void );

/**
 * @brief Initialize a process execution stack.
 *
 * Initializes the process stack so that the process can begin
 * execution through the Cortex-M7 context-switch mechanism.
 *
 * @param[in,out] pcb
 *     Process control block to initialize.
 *
 * @return
 *     MAXRTOS_OK if the stack was initialized successfully.
 *     MAXRTOS_ERR_INVALID_ARG if pcb or any required PCB field
 *     is invalid.
 */
maxrtos_status_t maxrtos_arch_init_stack(
    maxrtos_process_control_block_t * pcb );

/**
 * @brief Set the architecture-layer current process.
 *
 * Updates the process control block used by the context-switch
 * mechanism as the currently executing process.
 *
 * A NULL value indicates that there is no process context to save.
 * This state is used when starting the first process and when the
 * current process context has been discarded during fault recovery.
 *
 * @param[in] pcb
 *     Process control block of the currently executing
 *     process, or NULL when no current context exists.
 */
void maxrtos_arch_set_current_pcb( maxrtos_process_control_block_t * pcb );

/**
 * @brief Set the process for the next context switch.
 *
 * Updates the process control block that shall be restored by the
 * next PendSV context switch.
 *
 * @param[in] pcb
 *     Process control block to restore.
 *
 * @pre pcb shall not be NULL when a context switch is requested.
 */
void maxrtos_arch_set_next_pcb( maxrtos_process_control_block_t * pcb );

/**
 * @brief Get the architecture-layer current process.
 *
 * Returns the process control block currently registered with the
 * architecture context-switch mechanism.
 *
 * @return
 *     Pointer to the current process control block.
 *     NULL if no process context is currently registered.
 */
maxrtos_process_control_block_t * maxrtos_arch_get_current_pcb( void );

/**
 * @brief Return the process that the pending context switch will run.
 *
 * @return
 *     Pointer to the next process control block.
 *     NULL if no switch has been requested.
 */
maxrtos_process_control_block_t * maxrtos_arch_get_next_pcb( void );

/**
 * @brief Make the kernel's part of a yield, for the SVC handler.
 *
 * Chooses the next process and delivers its blocking call's result. The MPU
 * and privilege need no change, since it is in the same partition.
 *
 * @param[in,out] current
 *     The running process.
 *
 * @return
 *     The process to switch to, or NULL if @p current keeps the CPU.
 *
 * Not for application use.
 */
maxrtos_process_control_block_t * maxrtos_arch_yield(
    maxrtos_process_control_block_t * current );

/**
 * @brief Prepare the hardware and the process for its restore.
 *
 * Called once by the PendSV handler, after the outgoing context is saved
 * and before the incoming one is restored. In order, it:
 *   1. configures the MPU for the process's partition
 *      (maxrtos_arch_mpu_configure_for_next_pcb()),
 *   2. applies its privilege level: CONTROL.nPRIV follows the privilege of
 *      the process's partition (maxrtos_arch_partition_is_privileged()), and
 *      is written only if it differs, and
 *   3. delivers a completed blocking call's result: if the kernel completed
 *      an operation the process was blocked in (ipc_result_pending), writes
 *      ipc_result into its saved exception frame as the system-call return
 *      value (r0) and clears the flag.
 * Steps 2 and 3 run only if step 1 succeeds.
 *
 * @param[in,out] pcb
 *     Process about to be restored.
 *
 * @return
 *     MAXRTOS_OK, or the MPU configuration error. The PendSV handler
 *     treats an error as fatal.
 */
maxrtos_status_t maxrtos_arch_prepare_next_pcb(
    maxrtos_process_control_block_t * pcb );

/**
 * @brief Declare a partition a system partition (privileged).
 *
 * Partitions are unprivileged by default, which is what application
 * partitions must be: a privileged process can reprogram the MPU, mask
 * interrupts and, when PRIVDEFENA is set, access all memory, so it is not
 * isolated at all. Only partitions that hold platform software (for
 * example a driver partition) are made privileged, and all of their
 * processes are, since they share one memory domain.
 *
 * Called from the generated configuration, before the scheduler starts.
 *
 * @param[in] partition_id
 *     Partition to configure. Ignored if out of range.
 *
 * @param[in] privileged
 *     true to run the partition's processes privileged.
 */
void maxrtos_arch_set_partition_privileged(
    maxrtos_partition_id_t partition_id,
    bool privileged );

/**
 * @brief Whether a partition's processes run privileged.
 *
 * @return
 *     true if partition_id was declared a system partition, or is
 *     MAXRTOS_INVALID_PARTITION_ID (the architecture idle context).
 *     false otherwise, including for out-of-range identifiers.
 */
bool maxrtos_arch_partition_is_privileged(
    maxrtos_partition_id_t partition_id );

/**
 * @brief Request a context switch.
 *
 * Pends the Cortex-M7 PendSV exception. The requested context switch
 * is performed when PendSV is serviced.
 *
 * The current and next process state shall be configured before this
 * function is called.
 */
void maxrtos_arch_request_context_switch( void );

/**
 * @brief Initialize the Cortex-M7 context-switch mechanism.
 *
 * Configures the architecture state required for PendSV-based
 * context switching, including the PendSV exception priority.
 *
 * This function shall be called once during system initialization
 * before process execution begins.
 */
void maxrtos_arch_context_switch_init( void );

/**
 * @brief Start execution of the first process.
 *
 * Initializes the architecture context-switch state for the first
 * process and requests a PendSV exception to transfer execution to
 * that process.
 *
 * No process context is expected to be active when this function is
 * called.
 *
 * @param[in] pcb
 *     Process control block of the first process.
 *
 * @pre pcb shall not be NULL.
 * @pre pcb shall contain an initialized process stack.
 *
 * @note This function does not return during normal operation.
 */
void maxrtos_arch_start_first_process( maxrtos_process_control_block_t * pcb );

#endif /* MAXRTOS_ARCH_CORTEX_M7_CONTEXT_SWITCH_H */
