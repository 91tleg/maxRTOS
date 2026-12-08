/**
 * @file systick.h
 * @brief Cortex-M7 SysTick integration.
 */

#ifndef MAXRTOS_ARCH_CORTEX_M7_SYSTICK_H
#define MAXRTOS_ARCH_CORTEX_M7_SYSTICK_H

#include "maxrtos/kernel/frame.h"
#include "maxrtos/kernel/partition.h"

/** @brief Set the frame schedule and partition table the handler uses. */
void maxrtos_arch_systick_init(
    maxrtos_frame_schedule_t const * schedule,
    maxrtos_partition_table_t * table );

/** @brief The registered frame schedule, or NULL. */
maxrtos_frame_schedule_t const * maxrtos_arch_get_frame_schedule( void );

/**
 * @brief Advance the kernel tick, and request a context switch if the
 *        scheduler picks another process.
 */
void maxrtos_arch_systick( void );

#endif /* MAXRTOS_ARCH_CORTEX_M7_SYSTICK_H */
