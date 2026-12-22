/**
 * @file context_switch.h
 * @brief Cortex-M7 context switching.
 *
 * FPU: a process has no FPU state until its first FPU instruction. Switching
 * from a process with state to one without wipes the registers, so values do
 * not leak between processes. A privileged process that clears CONTROL.FPCA
 * gives up that protection.
 *
 * Stack: each process needs room for its saved context and exception frame,
 * 68 bytes or 204 with FPU state. A process whose stack pointer has left its
 * stack is treated as faulted (see maxrtos_arch_context_invalid()).
 *
 * Handlers: the kernel's handlers never touch the FPU registers. An
 * application handler may, but a process without FPU state can then read
 * what it leaves there.
 */

#ifndef MAXRTOS_ARCH_CORTEX_M7_CONTEXT_SWITCH_H
#define MAXRTOS_ARCH_CORTEX_M7_CONTEXT_SWITCH_H

#include <stdbool.h>

#include "maxrtos/kernel/process.h"

extern maxrtos_process_control_block_t * g_maxrtos_current_pcb;
extern maxrtos_process_control_block_t * g_maxrtos_next_pcb;

/**
 * @brief Fault a process whose stack cannot hold its context.
 *
 * Called by PendSV with interrupts masked. The health monitor's memory access
 * policy applies. If it would let the process continue, the kernel calls
 * maxrtos_fatal(). Not for application use.
 */
void maxrtos_arch_context_invalid( void );

/**
 * @brief Prepare a process's stack for its first run.
 *
 * @return MAXRTOS_OK, or MAXRTOS_ERR_INVALID_ARG if pcb or a field it needs
 *         is invalid.
 */
maxrtos_status_t maxrtos_arch_init_stack(
    maxrtos_process_control_block_t * pcb );

/**
 * @brief Set the running process.
 *
 * NULL means there is no context to save: before the first process, or after
 * fault recovery discarded it.
 */
void maxrtos_arch_set_current_pcb( maxrtos_process_control_block_t * pcb );

/**
 * @brief Set the process PendSV restores next. Not NULL when a switch is
 *        requested.
 */
void maxrtos_arch_set_next_pcb( maxrtos_process_control_block_t * pcb );

/** @brief The running process, or NULL. */
maxrtos_process_control_block_t * maxrtos_arch_get_current_pcb( void );

/** @brief The process set to run next, or NULL. */
maxrtos_process_control_block_t * maxrtos_arch_get_next_pcb( void );

/**
 * @brief The kernel's part of a yield, for the SVC handler.
 *
 * The next process is in the same partition, so the MPU and privilege stay.
 * Not for application use.
 *
 * @return The process to switch to, or NULL if current keeps the CPU.
 */
maxrtos_process_control_block_t * maxrtos_arch_yield(
    maxrtos_process_control_block_t * current );

/**
 * @brief Get a process ready to be restored, from PendSV.
 *
 * Configures the MPU for its partition, then sets its privilege level and
 * delivers the result of a completed blocking call in r0.
 *
 * @return MAXRTOS_OK, or the MPU error, which PendSV treats as fatal.
 */
maxrtos_status_t maxrtos_arch_prepare_next_pcb(
    maxrtos_process_control_block_t * pcb );

/**
 * @brief Set whether a partition is a system partition (privileged).
 *
 * A privileged process is not isolated: it can reprogram the MPU and mask
 * interrupts. Use it only for platform software. Called by the generated
 * configuration before the scheduler starts. An out-of-range ID is ignored.
 */
void maxrtos_arch_set_partition_privileged(
    maxrtos_partition_id_t partition_id,
    bool privileged );

/**
 * @brief Whether a partition's processes run privileged.
 *
 * True for system partitions and the idle context
 * (MAXRTOS_INVALID_PARTITION_ID), false for out-of-range IDs.
 */
bool maxrtos_arch_partition_is_privileged(
    maxrtos_partition_id_t partition_id );

/** @brief Pend PendSV. Set the current and next processes first. */
void maxrtos_arch_request_context_switch( void );

/** @brief Set up PendSV. Call once, before any process runs. */
void maxrtos_arch_context_switch_init( void );

/**
 * @brief Switch to the first process. Does not return in normal operation.
 *
 * @param pcb First process. Not NULL, with its stack initialized.
 */
void maxrtos_arch_start_first_process( maxrtos_process_control_block_t * pcb );

#endif /* MAXRTOS_ARCH_CORTEX_M7_CONTEXT_SWITCH_H */
