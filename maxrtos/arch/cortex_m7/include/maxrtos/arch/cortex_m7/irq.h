/**
 * @file irq.h
 * @brief NVIC side of partition-owned interrupts.
 *
 * SysTick and the partition lines share one priority, above PendSV and below
 * SVC. So they do not preempt each other or a system call, and need no locks.
 */

#ifndef MAXRTOS_ARCH_CORTEX_M7_IRQ_H
#define MAXRTOS_ARCH_CORTEX_M7_IRQ_H

/**
 * @brief Set the priorities and enable what the first slot needs. Called at
 *        scheduler start. Does nothing if no partition owns a line.
 */
void maxrtos_arch_irq_init( void );

/**
 * @brief Enable the armed lines of the partition whose slot it is, and
 *        disable every other owned line.
 */
void maxrtos_arch_irq_sync( void );

/** @brief Handler of every partition-owned line. For the vector table. */
void MaxRTOS_IRQ_Handler( void );

#endif /* MAXRTOS_ARCH_CORTEX_M7_IRQ_H */
